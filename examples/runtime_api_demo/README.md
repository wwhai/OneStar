# ESP32 宿主运行时 API 示例

这是一个独立的 ESP-IDF 宿主工程，用虚拟 LVGL 显示和模拟输入演示运行时接口，不驱动实际屏幕，也不下载或安装应用。

## 演示内容

[runtime_demo.c](main/runtime_demo.c) 按顺序演示创建运行时、配置原生库策略、启动预装应用、注册宿主 Lua 模块、轮询、转发按键和触摸、注销模块、停止和销毁。按键 `ok` 和屏幕中心的 `down` 触摸由示例主动模拟，不来自硬件。

[配套应用](apps/demo-host-api/) 在生命周期回调中输出收到的事件，并调用宿主提供的 `host.message()`。模块在 `os_rt_start` 返回后注册，因此应用只能在之后的回调中使用它，不能在顶层代码或 `onStart` 中使用。示例随后注销模块并验证已保存的函数也不可调用。

实际宿主应使用自己的显示和输入驱动，在同一运行时/UI 任务中转发真实事件；不应照搬本示例的模拟事件。停止或销毁失败时，示例保留相关资源并重试，不卸载存储或释放 LVGL。

## 准备与构建

宿主须预先准备 FAT 文件系统，并将配套应用的 `manifest.json` 和 `app.lua` 放在 `/store/apps/demo-host-api/`。默认 ESP PAL 使用 Flash 中名为 `store` 的分区，挂载失败时不会格式化。分区及存储由宿主管理；不要直接覆盖已有设备数据。

先激活 ESP-IDF 环境，在项目根目录执行：

```powershell
idf.py -C examples\runtime_api_demo -B "$PWD\.temp\idf-runtime-api\build" `
  "-DSDKCONFIG=$PWD\.temp\idf-runtime-api\sdkconfig" build
```

已使用 ESP-IDF 6.1.1 交叉构建 ESP32；尚未在真实硬件上验证。

可通过 `OneStar runtime API example` 配置预装应用 ID 和虚拟显示尺寸。修改 ID 时，宿主必须提供与该 ID 对应的应用；要复现本示例日志，应用还须实现相同的模块和事件回调。

在设备上启动后，应用依次记录 `START`、`MODULE Hello from host`、`KEY ok`、`TOUCH down`、`MODULE_UNREGISTERED` 和 `STOP`。本示例使用的分区表及固件构建可能不适合现有设备；烧录前须确认目标、备份及分区布局。

## PC 验证

在已配置的模拟器构建目录中运行：

```powershell
cmake --build build --target runtime_api_demo_test
ctest --test-dir build -R "^runtime_api_demo$" --output-on-failure
```

测试使用 mock 文件回调读取配套应用，验证模块调用和撤销、模拟输入、不同显示尺寸、应用不存在及注册失败；它不验证真实硬件。
