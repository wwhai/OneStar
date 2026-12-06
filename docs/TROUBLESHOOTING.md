# 故障排查

先记录操作、错误码和日志，再对照 [README 当前状态](../README.md#当前状态) 与对应规范。不要为排查而删除应用数据、事务日志或备份；设备操作和格式化须由设备使用者确认。

| 现象 | 检查 |
| --- | --- |
| 模拟器无法启动或缺少 DLL | 确认 CMake、编译器、SDL2 和 PATH 与 [Windows 构建说明](../README.md#windows-模拟器)一致；使用同一工具链的构建和 CTest。 |
| 模拟器未显示内容 | 检查终端中的 SDL/LVGL 初始化错误和仓库地址；设备示例使用虚拟显示，真实屏幕需要宿主提供驱动。 |
| 模拟器无法获取仓库或详情 | 检查网络、仓库 URL、`--offline`/F1 状态和服务是否运行。HTTP 仅用于显式开启免签的开发模式，生产配置使用 HTTPS。 |
| `OS_ERR_SIGNATURE` | 核对原生库公钥和签名；模拟器还须核对仓库公钥、签名文件及免签选项。已签名原生库仍需正确的原生公钥。 |
| `OS_ERR_CHECKSUM` 或包安装失败 | 检查仓库 detail 的 `package_sha256`、下载的 `.onepkg` 是否对应，以及生成仓库期间客户端是否读到了不同版本；不要跳过校验。 |
| `OS_ERR_MANIFEST_INVALID` | 运行 `onepkg_cli.py validate <manifest或目录>`；检查必填字段、枚举、权限以及开发者 manifest 是否误写 `publisher.verified`。 |
| `OS_ERR_DEPENDENCY` | 安装时检查依赖是否存在于仓库索引且版本满足约束（精确版本或 `^`）；循环依赖或超过 4 层嵌套也会返回该错误。运行时启动失败时检查必需依赖是否仍安装且版本匹配。 |
| `OS_ERR_LIMIT` | 单次安装需要安装超过 12 个依赖组件。 |
| `network API unavailable` | ESP32 默认 PAL 不实现 HTTP；如需联网，宿主须注入 `http_get` 回调并负责 TLS 和时间源。 |
| `OS_ERR_ARCH` | 检查应用 manifest、`libs/<arch>/` 和库头中的架构；Xtensa 文件还需针对实际 ESP32 或 ESP32-S3 指令集构建。 |
| `OS_ERR_PERMISSION` 或 `OS_ERR_UNRESOLVED_SYM` | 检查应用与库元数据中的权限、`--import` 和 [OneAPI 白名单](../tools/one_api_whitelist.json)；外设能力未由宿主提供时可能返回 `OS_ERR_UNSUPPORTED`。 |
| `OS_ERR_RELOCATION` 或打包报告不支持的 ELF 重定位 | 检查编译器、目标架构及 [OneNB 重定位规范](ONENB_SPEC.md)。工具不支持的指令和超出可表示范围的地址必须拒绝，不应忽略错误。 |
| 编译器生成 `memcpy` 等未声明符号 | `build` 的 `-O2 -ffreestanding` 不能保证任意源码不调用辅助函数；调整源码或自行编译后使用 `pack-lib`，不要把不受支持的符号伪装成白名单项。 |
| Lua 启动失败或重载不生效 | 检查 `app.lua` 是否返回表、日志中的错误行号，以及编辑的是安装目录还是源目录。当前以 `R` 触发重载；更新源目录后须重新生成仓库并更新应用。 |
| `OS_ERR_BUSY` 且停止失败 | 检查原生任务是否协作退出。保留运行时、代码和资源，并按 [宿主集成指南](INTEGRATION.md) 稍后重试。 |
| `OS_ERR_STORAGE`、挂载或事务恢复失败 | 检查空间和底层存储错误。无法完成或回滚的事务、无法使用的备份会尝试移到 `/store/quarantine/`；若隔离也失败，初始化会返回错误。先分析隔离副本再决定清理，不要自动格式化分区或清空模拟数据。 |
| Windows 生成仓库时文件被占用 | 工具会短暂重试正在读取的文件；若持续占用仍会报错。关闭占用后重试，仓库更新按文件进行而非整仓原子切换。 |

测试命令与跨编译器说明见 [README 测试](../README.md#测试)。设备行为、真实断电、IDF 5.x 和完整性能阈值不能仅凭桌面结果判定。
