# 应用与原生库开发指南

本指南对应当前实现；完整字段、格式和设计目标分别见 [应用包规范](PACKAGE_SPEC.md)、[功能需求](FUNCTIONAL_REQUIREMENTS.md) 和 [OneNB 规范](ONENB_SPEC.md)。

## 1. 应用目录

最小示例见 [demo-hello](../apps/demo-hello/)，包含 `manifest.json`、`app.lua` 和 32×32 RGB565 的 `icon.bin`。入口必须返回生命周期表：

```lua
local app = {}

function app:onStart(ctx)
    self.title = os.ui.label({text = "Hello!", x = 35, y = 30})
    os.log.print("Started " .. ctx.id)
end

function app:onStop()
    os.ui.destroy(self.title)
end

return app
```

可选回调包括 `onLoop(dt)`、`onTouch(x, y, event)`、`onKey(key, pressed)`；`dt` 单位为毫秒。键值包括 `up/down/left/right/back/ok`；`pressed` 在按下时为 `true`、松开时为 `false`。触摸事件为 `down/move/up`。

## 2. manifest 与权限

从 [示例 manifest](../apps/demo-hello/manifest.json) 出发，填写应用标识、版本、分类、描述、发布者、架构、权限和时间等字段。完整约束以 [应用包规范](PACKAGE_SPEC.md) 和 `validate` 的结果为准。

- 开发者 manifest 不得包含 `publisher.verified`；该字段由仓库服务端生成，只有通过签名校验的仓库数据才能显示认证标识。
- Lua `os.net.http_get` 需要在应用 `permissions` 中声明 `net`，且需要宿主提供 PAL 网络回调；ESP32 默认 PAL 不提供 HTTP。原生库声明的每项权限也必须出现在应用 manifest 中。
- OneSim 演示商店在用户确认后自动安装必需组件；ESP32 运行时不负责发现或安装应用，须由宿主准备依赖。可选依赖不会被自动安装，缺失时按降级路径处理。
- 依赖版本使用精确版本或 `^` 前缀约束；仓库中的版本不满足约束时安装返回 `OS_ERR_DEPENDENCY`，不会静默升级已安装的组件。
- 依赖超过单次安装数量上限时返回 `OS_ERR_LIMIT`。
- 运行时启动时会递归校验必需依赖仍已安装且版本满足约束；手动卸载依赖组件后，其依赖方会返回 `OS_ERR_DEPENDENCY`，不会带着缺失组件启动。
- 原设计第 7.2 节中的 `verified` 和缩略 UUID 只是字段示意，不可直接作为开发者 manifest 使用。

在项目根目录运行：

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py validate apps\demo-hello
.\.venv\Scripts\python.exe tools\onepkg_cli.py pack-app apps\demo-hello `
  --out .temp\developer\demo-hello.onepkg
```

`validate` 检查 manifest；`pack-app` 同时打包应用文件。Python 环境和依赖安装方法见 [README](../README.md)。

## 3. Lua API

| 命名空间 | 当前接口 |
| --- | --- |
| `os.ui` | `label`/`text`、`button`、`container`、`image`、`image_data`、`set_image_data`、`display_size()`、`line`、`rect`、`point`、`set_text`、`set_pos(object, x, y)`、`destroy` |
| `os.timer` | `start(ms, callback, repeat)`、`cancel(id)` |
| `os.fs` | `read(path)`、`write(path, data)`；仅访问应用 `data` 目录 |
| `os.net` | `http_get(url, callback)`；回调接收 `body, error` |
| `os.log` | `print(...)` |
| `os.adc` | `read()`；需声明 `adc` 权限，返回 `millivolts, simulated`，失败为 `nil, error` |

文件读写失败返回 `nil, error`。普通 Lua 文件和单个网络响应分别限制为 64 KB、32 KB。`require` 优先查找应用 `data` 和应用目录，再查找已注册的原生模块与内置模块。

`label` 可设 `monospace=true` 使用内置 UNSCII 16 等宽 ASCII 字体（每字符 8 像素），用于网格小游戏；不用于中文文本。`set_pos` 坐标必须是 -32767 至 32767 的整数。

`os.ui.display_size()` 返回运行时所在显示器的逻辑宽度和高度（像素）；宿主将运行时放在显示器上的局部容器时，容器可用面积可能更小。`os.ui.image` 的 RGB565 图片宽高不得超过显示器或 LVGL 的单边 2047 像素限制，图片数据不得超过 150 KiB；实际可用内存不足时仍会失败。`os.ui.image_data({data=bytes, width=w, height=h})` 从 RGB565 字节串创建可变图片；省略 `data` 时创建全黑图片，避免通过 Lua 堆传入大块初始化数据。`os.ui.set_image_data(image, bytes)` 要求字节数与原图片完全相同，并立即使图片失效重绘。

`os.ui.text` 是 `label` 的别名；两者都支持 `color=0xRRGGBB`。绘图对象同样由 `os.ui.destroy` 销毁，创建时可用 `parent` 指定容器：

```lua
os.ui.rect({x=12, y=18, width=120, height=70,
    color=0x203040, border_color=0x80C0FF, border_width=2, radius=6})
os.ui.line({x1=20, y1=80, x2=110, y2=110, color=0xFF8040, width=3})
os.ui.point({x=64, y=64, size=6, color=0x40D080})
os.ui.text({x=20, y=120, text="Canvas", color=0xFFFFFF})
```

颜色使用 24 位 RGB 整数。线段端点和矩形位置相对其父对象；点的 `x`、`y` 表示圆点中心，`size` 是直径（默认 3 像素）。线和点默认黑色；文本与矩形未指定颜色时使用 LVGL 样式默认值。矩形的 `width`、`height` 必须为正数；边框和圆角可选，默认无边框、直角。

`os.adc.read()` 只访问宿主选择的单路输入，应用不能选择任意 GPIO。PC 默认返回 `1650, true`，表示固定模拟值；ESP32 校准读数返回 `毫伏值, false`，未配置返回 `nil, "not initialized"`，不会用模拟值或估算电压伪装成功。配置和量程限制见 [宿主 ADC](INTEGRATION.md#6-adc-电压输入)。

## 4. OneSim 工作流

首次使用时先按 [README 的 Windows 模拟器构建步骤](../README.md#windows-模拟器)配置并编译，生成 `build\onesim.exe`。之后在项目根目录启动 OneSim，即可直接从 `apps` 选择并运行本地示例，无需 HTTP 服务：

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;' + $env:PATH
.\build\onesim.exe --root .temp\developer-simroot --resolution 640x480
```

选择示例即运行；编辑源目录中的 `app.lua` 后按 `R` 重载，`Esc` 返回列表。数据文件写入模拟目录的 `store\apps\<id>\data`，不会写入源目录；本地模式默认禁用网络。启动目录不是项目根目录时，用 `--apps-root` 指定示例目录。

Windows 窗口菜单栏的 `Apps` 用于选择并切换应用；`View > App Info` 和 `View > Logs` 分别打开独立的信息和日志窗口，应用继续运行。联网模式的 `Apps` 只列出已安装的应用。日志同时保留终端输出；窗口仅在内存中保存最近 64 条，每条最多 255 字节（含级别和标签），截断的不完整 UTF-8 字节显示为替换字符，重启后清空。macOS 和 Linux 暂无原生菜单，仍可使用模拟画面的应用列表和终端日志。

Windows OneSim 用系统中文字体补充模拟画面的内置字库；可显示的字符取决于系统字体，非基本多文种平面的字符仍可能缺字。系统字体不可用时启动会在终端提示并使用内置字库。ESP32 字库不受此设置影响。

需要测试联网商店时，在两个终端分别启动本地开发仓库和模拟器：

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py serve --root apps `
  --output .temp\developer-repo --port 18080
```

```powershell
$env:PATH = 'C:\msys64\mingw64\bin;' + $env:PATH
.\build\onesim.exe --repo http://127.0.0.1:18080 `
  --root .temp\developer-simroot --allow-unsigned
```

在商店浏览并安装 `demo-hello`，启动后可编辑隔离目录中的 `store\apps\demo-hello\app.lua`，按 `R` 重载；`Esc` 返回商店，`F1` 切换离线模式。源目录 `apps\demo-hello` 的修改不会自动写入已安装副本。要通过仓库分发修改，先提升 manifest 的 `version` 或 `build`，停止并重新运行 `serve` 生成仓库，再在模拟器商店中刷新并更新应用；服务不会自动重新打包源目录。

仓库和模拟文件系统分别使用隔离目录；`--allow-unsigned` 只用于本地仓库开发。需要加载未签名 OneNB 时，还须显式指定 `--allow-unsigned-native`。

可在模拟器命令后添加 `--resolution 480x320`、`--resolution 640x480` 或 `--resolution 800x480` 选择逻辑画布，默认是 `320x240`。窗口初始为 960×720，可调整大小，按比例显示画面，宽高比不同时留黑边。商店内容区域适配画布；多数内置示例按 320×240 布局，在更大的画布中居中但不自动放大。自行车码表示例需要至少 640×480，较小画布显示提示。此参数不改变设备端分辨率或字体大小。

## 5. 编写和打包 OneNB

库入口为 `esnb_main`，可选导出 `esnb_on_unload`；可编译的结构体、函数指针和 `ONENB_CALL` 定义见 [onenb.h](../core/include/onenb.h)。Windows 的 x86-64 OneNB 使用 ELF System V 调用约定。

应用按 `libs/<arch>/` 放置库文件，支持 `xtensa`、`riscv32` 和 `x86_64`。`build` 默认 Xtensa 编译器针对 ESP32-S3；为 ESP32 构建时使用 `--cc xtensa=xtensa-esp32-elf-gcc`。OneNB 的 `xtensa` 字段不区分芯片，作者须确保指令集与目标兼容。

例如，将 `native.c` 和 `native.json` 替换为自己的源码和元数据，并使对应交叉编译器位于 PATH。示例假定源码定义了 `esnb_on_unload`；否则删除该 `--export` 参数：

```powershell
.\.venv\Scripts\python.exe tools\onepkg_cli.py build native.c `
  --arch xtensa --arch riscv32 --meta native.json `
  -I core\include --out .temp\native-output --export esnb_on_unload
```

工具自动导出 `esnb_main`。直接引用 `es_*` 时，使用 `--import` 声明 [白名单](../tools/one_api_whitelist.json) 内的符号并配置对应权限；通过 `api` 函数表调用不需要声明导入。`--sign-key` 接收外部管理的 Ed25519 PEM 私钥；已签名库运行时需要匹配的原生公钥。

库任务须主动检查 `api->task_stop_requested()`；无法及时停止时运行时保留资源并要求宿主重试。原生 Lua 栈接口仅可在受保护的 Lua 回调内使用。编译器生成了未列入白名单的 libc 辅助函数，或 ELF 重定位不受支持时，打包会明确失败；`-O2 -ffreestanding` 不能保证任意源码都可打包。

## 6. 新增示例验收

目录为 [秒表](../apps/demo-stopwatch/)、[串口文本](../apps/demo-serial-text/)、[贪吃蛇](../apps/demo-snake/)、[上100层](../apps/demo-climb/)、[电压](../apps/demo-voltage/)、[自行车码表](../apps/demo-cycling/) 和 [NES 模拟器](../apps/demo-nes/)。除码表外，示例按 320×240 布局，在更大的显示区域中居中；OneSim 支持方向键/WASD、空格/回车以及屏幕按钮。贪吃蛇和上100层使用图形对象绘制角色、食物和平台，秒表使用动态图形表盘。电压指示器的显示范围是 0～3.3V+，超过该范围时停在右端，完整读数以文本为准。两个游戏单次循环最多推进 250 ms，避免宿主长时间阻塞后立即跨越大量游戏状态。秒表使用运行时传入的实际 `dt`，并不限制为游戏的时间步长。

使用第 4 节的隔离命令启动 OneSim，本地列表应有八个应用（包括 Hello）；联网商店需先启动仓库并安装应用。以下为**手动验收流程**，不是硬件自动测试：

1. 安装 Stopwatch，确认开始、暂停时数字行为正确，复位显示 `00:00.000`。
2. 安装 Serial Text，启动一秒后终端输出 `Hello from OneStar.`，每秒一行，结束后停止；确认键重播。自己的 UTF-8 文本放在模拟根目录的 `store\apps\demo-serial-text\data\text.txt` 后重启应用，支持 LF/CRLF。文件缺失时明确使用演示文本；空文件不会播放，其他读取错误会显示并记录，不回退到演示文本。ESP32 输出到宿主控制台日志，而非另外初始化 UART 端口。设备字库可能不覆盖所有中文字形，但日志保留原文本。
3. 安装 Snake：`@` 是蛇头、`o` 是身体、`*` 是食物；每 150 ms 移动一格。禁止直接反向，每步最多接受一次转向。撞墙/身体失败，填满 16×10 棋盘获胜；确认键或 Reset 重开。
4. 安装 Climb 100，左右键每次平移一步，角色自动弹跳；落在平台上增长楼层计数，掉出画面失败，落在第100层获胜。确认键或 Restart 重开。
5. 安装 ADC Voltage，确认 `adc` 权限。启动五秒后显示并记录 `[SIM] 1.650 V`，随后每五秒一次。ESP32 需要先由宿主配置 ADC1；成功输出为 `[ADC] x.xxx V`，失败明确输出 `ADC error: ...`。退出应用后停止采样。
6. 使用 `--resolution 640x480` 启动 OneSim 并运行 Cycling Computer，确认显示速度、里程和骑行时间；所有数值固定，仅供界面演示。较小分辨率显示尺寸提示。
7. 建立 `.temp\developer-simroot\store\apps\demo-nes\data`，将用户自有的 iNES ROM 放入 `super-mario.nes`，使用隔离命令启动 OneSim 并运行 NES Emulator。确认 Mario 画面持续更新；NES 模块将帧缓冲直接写入可变图片，不经 Lua 大字符串传输。方向键/WASD 移动，Z/X 为 A/B，空格/回车为 Start，右 Shift 为 Select；按 `Esc` 退出后再次启动，确认模拟器线程和音频设备均已释放。ROM 不包含在应用包或仓库中。

周期任务由宿主轮询驱动；宿主阻塞时回调可能延迟，不补发历史采样，也不承诺硬实时精度。

自动测试 `ctest --test-dir build -R "^(lua_rt|apps)$" --output-on-failure` 在实际 Lua/LVGL 运行时中验证秒表、文本、ADC 权限/错误与 4999/5000 ms 边界、蛇的碰撞/满盘胜利及连续登上100层。文件和 ADC 使用测试依赖注入，不连接设备。
