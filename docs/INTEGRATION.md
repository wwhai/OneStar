# 宿主集成指南

本指南描述当前实现的接入方式；设计目标见 [功能需求](FUNCTIONAL_REQUIREMENTS.md)，实际状态和限制见 [项目 README](../README.md)。

## 1. 准备环境和组件

- ESP-IDF 运行时组件入口位于 [components/OneStar](../components/OneStar/)，需要与仓库其余目录一同分发；宿主将该目录加入 `EXTRA_COMPONENT_DIRS`，并在使用运行时的组件中声明 `REQUIRES OneStar`。可选的默认 ESP PAL 是独立的 [pal_esp32](../pal/pal_esp32/) 组件。[host_demo](../examples/host_demo/) 的 [CMakeLists.txt](../examples/host_demo/CMakeLists.txt) 同时引入两者。
- [runtime_api_demo](../examples/runtime_api_demo/README.md) 展示宿主模块注册、运行时生命周期和模拟输入转发；应用文件由宿主预先准备。
- 示例使用 [sdkconfig.defaults](../examples/host_demo/sdkconfig.defaults) 和 [分区表](../pal/pal_esp32/partitions_store.csv)：4 MB Flash、2 MB 工厂应用分区及 1.5 MB `store` FAT 分区。已有设备的分区安排须单独评估，不应直接覆盖。
- 此前用 ESP-IDF 5.3.1 和 6.1.1 分别交叉构建了 ESP32、ESP32-C3 无屏示例；其他版本及真实硬件行为尚未验证。
- 显示和输入驱动由宿主按板卡提供。无屏示例使用虚拟 LVGL 显示。
- 组件不提供商店、仓库客户端或 HTTP 实现；应用发现、文件准备、网络和 TLS 均由宿主负责。OneSim 中的商店仅用于演示和测试。
- 运行时及 OneNB 仍使用 `os_store.h` 中的错误码和数据类型，但 ESP32 组件不提供其中的商店生命周期、下载或安装函数。
- 仅引入运行时组件不会引入默认 PAL 的 FATFS、wear levelling 和 ADC 依赖。选择默认 PAL 时，将 `pal/pal_esp32` 加入 `EXTRA_COMPONENT_DIRS`，并在宿主组件的 `REQUIRES` 中列出 `pal_esp32`；示例还通过 `COMPONENTS main` 限制组件集合。
- 宿主自带 PAL 时，不引入 `pal_esp32`，并实现 `os_pal_default()`，返回在运行时生命周期内有效的 PAL。不要同时链接默认 PAL 和定义同名函数。OneNB 使用该函数返回的 PAL 访问任务本地上下文；传入运行时的 PAL 必须使用相同的 `thread_context_get/set` 函数。每个新任务的槽位须初始为 NULL，具体契约见 [os_pal.h](../core/include/os_pal.h)。

项目改名后，现有宿主需要将组件路径改为 `components/OneStar`，并将组件依赖改为 `OneStar`；示例 Kconfig 项使用 `ONESTAR_` 前缀。PC CMake 目标和构建选项也使用 `onestar_` 和 `ONESTAR_` 前缀，建议使用新的构建目录。包格式、`os_` API 与 `/store` 路径不变；已有示例的发布者 ID `onestore` 保持不变。

## 2. 配置和构建示例

先激活 ESP-IDF 环境，以下命令从项目根目录执行，并将生成文件放在独立目录：

```powershell
idf.py -C examples\host_demo -B "$PWD\.temp\idf-host\build" `
  "-DSDKCONFIG=$PWD\.temp\idf-host\sdkconfig" build
```

示例默认运行 `demo-hello`，可通过 `OneStar runtime example` 配置预装应用 ID 和虚拟显示尺寸。宿主必须自行准备 `/store/apps/<id>/manifest.json` 和 `app.lua`；示例不下载或安装应用。挂载失败不会格式化数据。

宿主自带 PAL 的组件边界可用构建测试验证，以下使用 ESP32 工具链：

```powershell
idf.py -C tests\idf_host_pal -B "$PWD\.temp\idf-pal-check\build" -DIDF_TARGET=esp32 `
  "-DSDKCONFIG=$PWD\.temp\idf-pal-check\sdkconfig" build
cmake "-DBUILD_DIR=$PWD\.temp\idf-pal-check\build" `
  "-DNM=xtensa-esp32-elf-nm" -P tests\idf_host_pal\check_dependencies.cmake
```

该测试只检查链接和组件依赖，不运行应用；其 PAL 不是可直接用于设备的完整实现。

## 3. 初始化顺序

完整实现见 [host_demo/main.c](../examples/host_demo/main/main.c)：

1. 宿主准备应用文件和存储。默认 PAL 使用 `os_pal_esp32_mount(false)` 挂载 `store`，也可由宿主实现自己的 PAL。
2. 宿主初始化 LVGL 显示和输入，用 PAL 与屏幕调用 `os_rt_create`。
3. 如需原生库，在启动前调用 `os_rt_configure_native` 配置公钥和池预算；默认不接受未签名原生库。
4. 调用 `os_rt_start(runtime, id)`，并检查返回值和 `os_rt_error`。运行时读取对应目录的 manifest，检查必需依赖，但不负责获取或安装它们。
5. 在同一个运行时/UI 任务中调用 `lv_tick_inc`、`os_rt_loop`、`lv_timer_handler`，并将输入转发给 `os_rt_key` 或 `os_rt_touch`。接口见 [os_lua_rt.h](../runtime/include/os_lua_rt.h)。

默认 ESP PAL 的 `http_get` 为空。宿主若允许应用联网，应复制默认 PAL，设置自己的 `http_get` 并保证该 PAL 在运行时的整个生命周期内有效；网络初始化、证书、TLS 和时钟均由宿主管理。应用还须声明 `net` 权限。

## 4. 运行与关闭

关闭时调用 `os_rt_destroy`，成功后再释放 LVGL 和卸载存储。停止或销毁返回错误时，相关运行时及代码资源仍需保留，宿主须稍后重试；不能强行释放仍在执行的原生任务。

## 5. 安全边界

- 已签名原生库需要正确的原生公钥；宿主实现网络时须自行验证 TLS 证书并管理时间源。
- ESP32 无 MMU：签名、白名单和权限预检不能隔离已运行的原生代码。
- 默认池按加载器实例统计，不是跨运行时的全局物理池；跨运行时引用计数尚未实现。
- 文件系统损坏、真实断电恢复、显示输入和硬件外设均需在目标板上单独验证。

## 6. ADC 电压输入

宿主选择本板空闲的 ADC1 引脚，在启动运行时前调用 `os_pal_esp32_configure_adc(gpio)` 并检查返回码；默认禁用，不假定开发板接线。应用声明 `adc` 权限后调用 `os.adc.read()`，只读取这一输入。

- 仅支持 ADC1，避免 ADC2/Wi-Fi 资源冲突；非法引脚或 ADC2 输入会报错。配置与读取应串行，不可与其他驱动争用 ADC1。已有 ADC 驱动的宿主可自行实现 PAL `adc_read_mv` 回调。
- 默认 PAL 每次采样创建一次 oneshot 单元与校准句柄，采样完成后释放；采用 IDF 的曲线/直线校准和 12 dB 衰减（旧版 IDF 名称为 11 dB），不以 `raw / 4095 * 3.3` 估算。没有可用校准数据时返回错误。
- 引脚允许电压与可校准量程依芯片而异，**不是所有 ESP32 都能准确测到 3.3 V**。请依据芯片数据手册接线并共地；不可直接输入 5 V 或更高电压，必要时使用合适的分压/保护电路。
- 返回值为校准后的整数毫伏及 `simulated=false`。PC 默认回调固定返回 1650 mV、`simulated=true`，示例明确显示 `[SIM]`。未配置、忙、校准不可用或读取失败均返回错误，不自动替换为模拟数据。

该接口仅扩展 PAL 与 Lua，不增加 OneAPI 白名单函数，不修改 OneNB ABI、分区表或默认 SDK 配置。ESP32 实际测量精度和外部接线仍需独立硬件验收。
