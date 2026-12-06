# OneStar

OneStar 是面向 ESP32 系列、供宿主作为 ESP-IDF component 集成的嵌入式 APP 平台库，核心提供 Lua 5.3 APP 运行时。仓库中的顶层 CMake、OneSim 和打包/仓库工具用于开发与验证，不是设备端发布形态。设计文档按主题整理于 [docs](docs/README.md)。

当前为实验性开发者预览，不保证 API 稳定性，不适用于生产。项目代码采用 [Apache License 2.0](LICENSE)，第三方组件与字体的许可见 [第三方声明](THIRD_PARTY_NOTICES.md)。
manifest 中的 SDK 兼容版本当前仍为 `1.0.0`；该数字不代表项目已达到稳定版，预览发行标识应与此兼容版本区分。

## 文档目录

| 文档 | 内容 |
| --- | --- |
| [docs/README.md](docs/README.md) | 文档索引、章节对应和阅读顺序 |
| [ARCHITECTURE.md](docs/ARCHITECTURE.md) | 项目定位、场景与系统架构 |
| [FUNCTIONAL_REQUIREMENTS.md](docs/FUNCTIONAL_REQUIREMENTS.md) | 各模块功能需求 |
| [ONENB_SPEC.md](docs/ONENB_SPEC.md) | OneNB 格式和生命周期规范 |
| [ONEAPI_SPEC.md](docs/ONEAPI_SPEC.md) | OneAPI 白名单契约 |
| [PACKAGE_SPEC.md](docs/PACKAGE_SPEC.md) | 应用包、manifest 和仓库元数据 |
| [ONESIM_DESIGN.md](docs/ONESIM_DESIGN.md) | OneSim 模拟器设计 |
| [QUALITY_SECURITY.md](docs/QUALITY_SECURITY.md) | 非功能需求、安全与风险 |
| [PROJECT_PLAN.md](docs/PROJECT_PLAN.md) | 规划结构、里程碑与跨平台路线 |
| [AI_PROMPTS.md](docs/AI_PROMPTS.md) | 原始 LLM 辅助开发提示词 |
| [INTEGRATION.md](docs/INTEGRATION.md) | ESP-IDF 宿主集成指南 |
| [APP_DEV.md](docs/APP_DEV.md) | Lua 应用、OneSim 和原生库开发 |
| [TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | 常见错误与排查 |

原始设计中的目标和规划不代表已完成；当前实现与验证限制见下方“当前状态”。

## 项目目录

| 目录 | 内容 |
| --- | --- |
| [core/](core/) | 共享核心、公开契约和 OneNB 加载器 |
| [runtime/](runtime/) | Lua 应用运行时和 API 绑定 |
| [pal/](pal/) | ESP32、SDL 和公共平台适配 |
| [sim/](sim/) | OneSim 入口和共享商店界面 |
| [ui/](ui/) | 商店 CLI |
| [tools/](tools/) | 打包、签名、格式和开发仓库工具 |
| [apps/](apps/) | 应用示例 |
| [examples/](examples/) | ESP-IDF 宿主示例 |
| [tests/](tests/) | C 单元测试与 Python 集成测试 |
| [config/](config/)、[cmake/](cmake/) | 字体、LVGL 和构建依赖配置 |
| [docs/](docs/) | 设计专题和开发指南 |

## 当前状态

- OneSim 默认直接运行本地示例；显式配置仓库时支持分类、详情、权限确认、安装/更新、卸载和离线切换。两种模式都支持按键热重载；可选组件当前不会自动安装。
- Lua 支持生命周期、受限 `require`、UI、定时器、数据目录、日志、声明 `net` 权限后的异步 HTTP GET，以及声明 `adc` 权限后的模拟输入电压读取。
- 仓库支持 Ed25519 签名；包的 SHA-256 与仓库详情绑定。未签名仓库只能显式开启开发模式，不能显示认证标识。
- OneNB 已接入 Lua 运行时：加载本架构库、验签、权限及配额预检、重定位、模块注册、定时器轮询和可重试卸载；同一加载器按 UUID、版本及内容复用库。测试覆盖真实 x86-64 ELF 的签名加载、Lua 调用和重载，并将 Xtensa/RISC-V 重定位与 GNU 链接器结果比较。必需组件依赖在确认后自动安装；跨运行时的共享池和引用计数仍未实现。
- ESP32 运行时组件不编译商店、仓库客户端或 HTTP 客户端；默认 ESP PAL 为可选组件。宿主负责应用发现、安装、显示、输入和网络。默认 PAL 使用 FATFS + wear levelling，网络回调由宿主提供。设备示例直接启动预装应用；修改后的示例尚未经实机验证。
- OneSim 演示商店的安装/升级使用事务日志；文件系统损坏或写入未落盘时无法保证恢复。已有内存统计只包含经 PAL 分配的内存，不包含任务栈和其他系统开销，不能证明完整设备资源指标。
## Windows 模拟器

需要 CMake、Ninja、C99 编译器、SDL2 和 Python。以下示例使用本机 MSYS2 MinGW 和 Espressif 的 CMake；其他安装路径请相应调整：

Windows 使用 SDL2 2.24 或更新版本时，模拟器会按显示器 DPI 渲染，避免系统再次模糊缩放；底层画面默认为 320×240 像素。显式设置的 `SDL_WINDOWS_DPI_SCALING` 环境变量优先。

```powershell
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tools\requirements.txt
$env:PATH = 'C:\Espressif\tools\ninja\1.12.1;C:\msys64\mingw64\bin;' + $env:PATH
cmake -S . -B build -G Ninja `
  -DCMAKE_C_COMPILER=C:\msys64\mingw64\bin\gcc.exe `
  -DCMAKE_PREFIX_PATH=C:\msys64\mingw64
cmake --build build
```

首次构建会下载固定版本及 SHA-256 的 Lua、LVGL、Monocypher；如果没有系统 libcurl，还会下载 libcurl。

在项目根目录运行，选择本地示例即可直接启动，不需要 HTTP 服务：

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;' + $env:PATH
.\build\onesim.exe --resolution 640x480
```

默认读取当前目录的 `apps`，可用 `--apps-root <目录>` 指定其他示例目录。运行时数据保存在 `--root` 指定的模拟目录，默认 `onesim_data`；不会写入示例源码目录。

Windows 窗口菜单栏的 `Apps` 可切换应用，`View` 可打开应用信息与日志窗口；应用继续运行。模拟画面使用系统中文字体补充内置字库。详细说明见 [应用开发指南](docs/APP_DEV.md#4-onesim-工作流)。

需要测试联网商店时，在两个终端分别运行：

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py serve --root apps --output repo --port 8000
```

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;' + $env:PATH
.\build\onesim.exe --repo http://127.0.0.1:8000 --allow-unsigned
```

默认窗口为 960×720，对应 320×240 的 3 倍缩放。Home/Esc 返回列表，R 重载当前应用；联网商店模式下 F1 切换离线模式，`--offline` 离线启动。本地示例模式默认禁用网络。生产仓库使用 HTTPS，并以 `--repo-key <文件>` 提供 32 字节原始 Ed25519 公钥；不要使用 `--allow-unsigned`。签名服务器使用 `serve --sign-key <私钥 PEM>`；私钥必须保存在项目外。

OneSim 可通过 `--resolution 320x240`、`--resolution 480x320`、`--resolution 640x480` 或 `--resolution 800x480` 设置逻辑分辨率，默认 320×240；窗口初始为 960×720，可调整大小，画面按比例显示，宽高比不同时留黑边。商店界面适配逻辑画布，部分示例仍使用 320×240 固定坐标。此设置只影响 OneSim，不改变 ESP32 宿主的显示配置或字体大小。

Windows 上替换正在读取的仓库文件时，工具会短暂重试；持续被占用仍会报错。仓库按文件更新，并非整仓原子切换，客户端可能需要重试更新期间的请求。

原生库使用独立的 `--native-key <文件>` 指定 32 字节原始 Ed25519 公钥；`--native-pool <字节数>` 设置池预算（0 或省略为 65536）。无公钥时默认拒绝所有原生库，开发环境可显式加 `--allow-unsigned-native` 接受未签名库；`--allow-unsigned` **只**影响仓库签名，不能替代原生库开关。已签名库始终要求正确的原生公钥。

方向键或 WASD 向 Lua 的 `onKey` 传递 `up/down/left/right`，空格和回车传递 `ok`；Esc 先传递 `back` 再返回商店。触摸事件为 `down/move/up`。

内置界面和示例默认使用 20px Noto Sans SC 字体子集，涵盖 ASCII 和已有常用中日文字形；其余既有 CJK 字形回退到 16px Noto Sans JP 子集，图标使用 LVGL 的 Montserrat 字体。字体许可见 [OFL-NotoSansSC.txt](config/OFL-NotoSansSC.txt) 和 [第三方声明](THIRD_PARTY_NOTICES.md)。这些字体不覆盖全部 Unicode；应用的名称和描述如使用其他字形，宿主需要扩充字体。设备端实际占用取决于构建配置。

## Lua 应用

应用目录包含 `manifest.json`、`app.lua` 和 32×32 RGB565 `icon.bin`。入口返回包含可选 `onStart(ctx)`、`onLoop(dt)`、`onStop()`、`onTouch(x,y,event)`、`onKey(key)` 的表。可参考 [demo-hello](apps/demo-hello)。

`os.ui.label/button/container/image` 创建控件，`os.ui.set_text/set_pos/destroy` 修改控件；按钮通过 `onClick` 回调，标签可设 `monospace=true` 使用等宽 ASCII 字体。`os.timer.start(ms, callback, repeat)` 返回可由 `os.timer.cancel(id)` 取消的定时器。`os.fs.read/write` 仅访问应用的 `data/`，失败返回 `nil, error`。`os.net.http_get(url, callback)` 的回调参数是 `body, error`；manifest 必须声明 `net` 权限。声明 `adc` 权限后可用 `os.adc.read()` 获取宿主模拟输入的毫伏值和模拟标记，失败返回 `nil, error`。普通 Lua 文件和单个网络响应分别限制为 64 KB、32 KB。

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py validate apps\demo-hello
.\.venv\Scripts\python.exe tools\onepkg_cli.py pack-app apps\demo-hello --out demo-hello.onepkg
```

### 商店示例

| 应用 | 内容与操作 |
| --- | --- |
| [Stopwatch](apps/demo-stopwatch/) | 带动态图形表盘的秒表；确认键开始/暂停，下方向键复位，也支持屏幕按钮 |
| [Serial Text](apps/demo-serial-text/) | 每秒向宿主日志输出一行；使用普通演示文本或应用数据目录中的 `text.txt`，不附歌曲歌词 |
| [Snake](apps/demo-snake/) | 图形贪吃蛇；方向键或按钮移动，撞墙/身体失败，填满棋盘获胜，确认键重开 |
| [Climb 100](apps/demo-climb/) | 图形上100层；自动弹跳，左右移动，掉出画面失败，登上100层获胜 |
| [ADC Voltage](apps/demo-voltage/) | 五秒后首次采样，此后每五秒显示并输出电压；图形指示范围为 0～3.3V+，具体读数仍以文本为准；ESP32 读取宿主选择的 ADC1，PC 明确显示 `[SIM]` |
| [Cycling Computer](apps/demo-cycling/) | 640×480 自行车码表静态界面；所有数据为演示值，不读取传感器 |

上述应用与 Hello 示例共七个条目，默认直接从 `apps` 加载。使用联网商店时，`serve --root apps` 自动打包它们；修改源应用后需要重新生成仓库，正在运行的仓库服务不会自动打包。用法及隔离验收命令见 [APP_DEV](docs/APP_DEV.md#6-新增示例验收)。

### OneNB

应用将各架构的 `.onenb` 放在 `libs\<arch>\`；启动时按文件名排序加载当前 PAL 架构的库，最多 32 个，每个文件最多 4 MiB。库权限必须逐项出现在应用 manifest 中，`provides_lua` 非空时允许注册 Lua 模块；同名模块由不同库注册会被拒绝。库可通过 `api->lua_*` 在其受保护的 Lua 回调内操作栈；定时器、工作任务及卸载回调不得操作 Lua 栈。`require` 优先读取应用 `data` 和应用目录中的 Lua 模块，再查已注册的原生模块和内置模块。

`onepkg_cli.py build` 编译并打包 C 源码，每个架构生成 `输出目录\<arch>\<源文件名>.onenb`。例如，将下面的文件名替换为库源码和元数据，并确保 ESP 交叉编译器在 PATH 中：

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py build native.c --arch xtensa --arch riscv32 `
  --meta native.json -I core\include --out native-output --export esnb_on_unload
```

使用 `--cc xtensa=编译器路径` 或 `--cc riscv32=编译器路径` 可覆盖默认编译器；多次指定 `--export` 声明需要导出的函数。Xtensa 默认编译器针对 ESP32-S3；为 ESP32 构建时应选择 `xtensa-esp32-elf-gcc`。OneNB 的 `xtensa` 架构字段不区分芯片，加载器不会检查处理器指令集，库作者须确保与目标芯片兼容。直接引用 `es_*` 符号时，还须用 `--import` 声明白名单符号并在元数据中声明相应权限；通过 `api` 函数表调用不需要声明导入。`build` 默认使用 `-O2 -ffreestanding`，但编译器仍可能生成 `memcpy` 等不在白名单中的辅助调用，此时打包会失败，需调整源码或编译方式。也可自行编译 ELF 对象后用 `pack-lib`；不支持的重定位会明确报错，不保证任意 C 源码或编译选项都能打包。

默认池按每个加载器独立统计，不是全局物理内存池：每库预留 `ram_required + heap_quota`，不包括代码、只读数据和加载器元数据。`mem_Nk` 配额为 N KiB，仅声明 `mem` 时为 8 KiB；多项 `mem_Nk` 会被拒绝。任务栈总预算为 `ram_required - data - bss`。原生任务须主动检查 `api->task_stop_requested()` 并退出；停止超时返回 `OS_ERR_BUSY`，宿主必须稍后重试 `os_rt_stop` 或 `os_rt_destroy`，不可释放仍在执行的代码。

需要加载原生库时，宿主在启动应用前调用 `os_rt_configure_native` 设置公钥和池预算。默认 SDL PAL 提供 GPIO mock 和 HTTP GET；ESP PAL 的 HTTP、GPIO/I2C/SPI/UART、MQTT 等接口由宿主注入，未提供的操作不可用。原生 HTTP 调用及响应回调在调用任务上同步执行。签名和权限检查不构成原生代码的硬件隔离。

## ESP-IDF

宿主将 [components/OneStar](components/OneStar/) 作为 ESP-IDF component 引入，提供 LVGL 显示和输入，并通过 `os_rt_create`、`os_rt_start`、`os_rt_loop` 管理应用。示例见 [宿主集成指南](docs/INTEGRATION.md)：无屏示例使用虚拟显示，直接运行预装应用，不联网、不提供商店；[运行时 API 示例](examples/runtime_api_demo/README.md) 展示模块注册与输入转发。

默认 ESP PAL 不提供 HTTP；应用使用 `os.net.http_get` 时，宿主需注入 `http_get` 回调，自行处理网络、TLS 和时间。应用仍需声明 `net` 权限。可选默认 PAL 的存储要求 FATFS 长文件名和 UTF-8；宿主也可提供自己的 PAL 和 OneNB 任务上下文，详见[集成指南](docs/INTEGRATION.md)。

此前使用 ESP-IDF 5.3.1 和 6.1.1 分别交叉构建了 ESP32、ESP32-C3 无屏示例，并检查了宿主自带 PAL 的组件边界；构建复用了已有依赖源码缓存。其他版本和实际硬件尚未验证。示例通过 `COMPONENTS main` 限制组件集合；宿主工程的其他依赖仍可能自行引入 HTTP。

## 测试

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;' + $env:PATH
ctest --test-dir build --output-on-failure
$env:ONESTAR_INTEGRATION_EXE = (Resolve-Path build\integration_harness.exe).Path
$env:ONESTAR_SIM_INTEGRATION_EXE = (Resolve-Path build\onesim_integration_harness.exe).Path
$env:ONESTAR_SIM_EXE = (Resolve-Path build\onesim.exe).Path
$env:ONESTAR_WSL_DISTRO = 'Ubuntu-24.04' # 按本机发行版调整
.\.venv\Scripts\python.exe -m unittest discover -s tests -p test_tools.py -v
```

Windows 的 x86-64 测试默认使用 WSL 内的 ELF GCC；Linux 使用 `cc`。也可在任意平台通过 `ONESTAR_X86_ELF_CC` 指定 ELF 编译器，并通过 `ONESTAR_X86_ELF_CC_ARGS` 指定额外参数，例如 Zig 的 `cc -target x86_64-linux-gnu -fno-sanitize=undefined`。将 ESP32、ESP32-S3 Xtensa 和 RISC-V 编译器及对应链接器加入 PATH 后，测试会比较实际 ELF 重定位与 GNU 链接结果。

本次 MinGW `-Wall -Wextra` 模拟器构建中，项目代码与测试未产生警告；固定版本的 LVGL `lv_tlsf.c` 对三个未使用参数产生警告。未修改上游或屏蔽警告，因此整个构建并非零警告。
