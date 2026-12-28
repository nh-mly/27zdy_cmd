# RMCustomTerminal：RoboMaster 2027 基础版自定义终端

电脑端 C++17 / Qt 6 / CMake 工程。第一版包含单路官方图传、基础状态、常用赛事操作、自定义字节收发、按需键鼠控制与异常恢复。没有引入 AI、双路图传、HUD 编辑器或吊射视频压缩。

## 在这台电脑上运行

- 直接打开 `dist/RMCustomTerminal/RMCustomTerminal.exe`，或者双击根目录 `启动终端.cmd`。
- 默认不会自动连接。选好运行模式与机器人身份后，点击“连接”。
- **本地联调**：服务器和 UDP 绑定地址使用回环，不需要修改电脑网卡。
- **现场模式**：服务器固定 `192.168.12.1:3333`，UDP 固定绑定 `192.168.12.2:3334`。必须先自行将现场有线网卡配置成 `192.168.12.2`；软件不修改系统网络。
- Client ID 使用所选机器人的十进制 ID。程序未提供扫描或自动猜测身份。

## 本地演示

双击 `本地演示.cmd`。脚本启动只监听本机的 C++ 模拟器，再启动终端的本地模式；关闭终端后回收模拟器。

模拟器发送可控的比赛状态与合成测试视频，并记录终端发送的指令。它不会模拟真实比赛经济、复活或性能选择的完整业务逻辑，因此“收到指令”不等于验证了真实裁判系统执行结果。

当前基础版为 **0.2.0**，已加入手册核对后的赛事限制。默认选择“联盟赛 3V3”；步兵对抗可在连接前切换。机械臂按键映射继续暂缓。更新内容和测试步骤见 [基础版规则补充说明](docs/basic-rules-update.md)。

准备、倒计时、判罚等演示可在项目目录的 PowerShell 中运行：

```powershell
.\本地演示.cmd -Scenario prepare
.\本地演示.cmd -Scenario countdown
.\本地演示.cmd -Scenario yellow
.\本地演示.cmd -Competition rmul1v1 -RobotId 3
```

每次只开一个演示，关闭终端后再启动下一个。模拟器增加了最小兑换扣款和性能选择返回逻辑；仍不是完整裁判系统。

## 构建、测试与打包

本机所需依赖已经放入 `.deps/`，构建辅助工具放入 `.tools/`，未修改系统 Qt 或 Anaconda。

双击 `编译项目.cmd`，或在 PowerShell 执行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 -Package
```

脚本完成 CMake 配置、Release 构建、CTest 与发布目录部署。单独运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\run.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\run.ps1 -Local -Connect
```

在其他电脑构建时，需准备 CMake >= 3.24、C++17 编译器、Qt >= 6.5（Core/Gui/Widgets/Network/Mqtt/Test）、Protobuf >= 3.15 和 FFmpeg 开发库。使用同架构、同编译器兼容的依赖。当前本机使用 MSVC x64、Qt 6.8.3、静态 Protobuf 3.20.3 和 FFmpeg 共享库。

通用 CMake 配置方式：

```text
cmake -S . -B build -DCMAKE_PREFIX_PATH="<Qt安装目录>;<Protobuf安装目录>" -DFFMPEG_ROOT="<FFmpeg开发包目录>" -DProtobuf_USE_STATIC_LIBS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

`CMakePresets.json` 的 `windows-local` 预设针对本机 Visual Studio 18 2026。使用 VS 2022 时，自行选 `Visual Studio 17 2022` 生成器及独立构建目录。当前未验证 Debug 与其他操作系统构建。

## 第一版已经接入的消息

订阅：

| Topic | 用途 |
| --- | --- |
| GameStatus | 阶段、倒计时、暂停，保留 2027 结果及结束原因字段 |
| RobotStaticStatus | 编号、最大血量、最大热量等 |
| RobotDynamicStatus | 当前血量、热量、剩余允许发弹量等 |
| GlobalLogisticsStatus | 己方经济 |
| RobotRespawnStatus | 待复活状态和进度 |
| RobotPerformanceSelectionSync | 性能选择返回状态 |
| RobotModuleStatus | 主控、电源、装甲、发射机构等模块状态及 42mm 安装权限 |
| PenaltyInfo | 判罚类型、时长、计数；本地遮挡与操作限制 |
| GlobalUnitStatus | 双方控制度字段及机器人状态数组缓存，字段含义仍须官方适配确认 |
| CustomByteBlock | 最多 300 B 自定义上传数据，保存到状态缓存，未定义业务解释 |

发送：

| Topic | 入口与限制 |
| --- | --- |
| CommonCommand | 最高 10 Hz；按赛事、兵种、阶段筛选；17mm 数量检查 10 的倍数；联盟赛检查金币 |
| RobotPerformanceSelectionCommand | 最高 10 Hz；联盟赛仅 3V3 步兵准备阶段可选，本局开始后锁定 |
| CustomControl | 十六进制输入；最多 60 B；不超过 75 Hz |
| KeyboardMouseControl | 默认关闭；手动确认后启用；保守采用 14 ms 周期，不超过 75 Hz |

联盟赛 3V3 仅开放重装兑换 42mm、步兵兑换 17mm；联盟赛步兵对抗不开放兑换或复活指令。通用系列赛配置保留协议中的 6 类菜单，对“远程兑换”等未另行规定参数含义的操作发送 `param=0`，仍须按目标赛事核对权限和参数。

MQTT 消息体是 Protobuf 二进制，Topic 是消息名，最大 QoS 1。控制值采用 QoS 0，事件操作采用 QoS 1，均不 retain。软件不将 MQTT ACK 视为业务成功。

## 官方图传

UDP 包头为 8 B 大端：帧号 uint16、分片号 uint16、当前帧总字节数 uint32。整包最大 1400 B，载荷最多 1392 B。

实现包括乱序重组、重复片去重、缺片超时、16 位帧号回绕、缓存上限、H.265 参数集与随机访问帧等待、断流恢复。分片序号按 0 起始实现；协议只描述了序号字段，现场需要确认其起始方式与 Annex-B 码流封装。

视频经 FFmpeg 软件解码，在后台线程处理，最新画面通过共享邮箱交给界面。当前使用 Qt 的图像绘制；是否能在目标电脑持续呈现 1080p60，需要进一步做现场负载和长时间测试。

## 键鼠控制

默认不开启。MQTT、比赛阶段和机器人在线/存活状态均满足条件后可勾选“启用键鼠控制”，确认官方键鼠来源已经选择自定义终端，再进入捕获。五秒倒计时、暂停、状态过期、战亡、离线或适用判罚会停用控制；联盟赛哨兵不开放人工控制。Esc、失焦、应用失活或断线会退出捕获，恢复后需重新主动启用。使用鼠标相对移动，Y 方向按协议向上为正；键盘位掩码只使用 bit0~15。

软件会尝试发送清零状态，但断网时清零包可能无法到达。因此机器人端必须有控制超时处理。鼠标移动量与机器人控制速度的映射需要和电控联调；未进行实机运动校准。

## 状态有效性与配置

- 尚未收到的字段显示“未接入”，真实数值 0 保持为 0。
- 超过新鲜度阈值显示“已过期”，不会继续把旧数据当作实时值。
- 断线自动重连并重新订阅；连接代次变化后丢弃旧请求。
- `config/default.json` 是首次运行模板。保存后的用户配置位于 Qt 的 `AppConfigLocation`（通常为 `%LOCALAPPDATA%/RoboMasterTeam/RMCustomTerminal/local.json`）。
- 可使用 `--config <路径>` 指定配置文件。日志写入用户 `AppLocalDataLocation/logs`，保留最近若干日文件。
- 当前 UI 展示的是状态子集；所有 `.proto` 中已接入字段会进入状态缓存，未增加复杂的全量数据面板。

## 目录

```text
src/app          程序装配、线程生命周期
src/core         配置、状态、日志
src/protocol     2027消息编解码、Topic及约束
src/network      MQTT与UDP收发
src/services     指令限频与键鼠输入
src/video        分片重组、FFmpeg解码、视频流程
src/ui           固定布局窗口与画面显示
proto            按2027手册维护的协议子集
tests            核心逻辑、赛事策略与真实本地MQTT往返测试
tools/simulator  C++本机模拟器与合成视频
scripts          构建、启动、打包和演示
docs             架构、协议基线与验证记录
dist             已部署的运行目录
```

Protobuf 生成代码由 CMake 输出到 `build/`，不应手动修改。

本项目已完成本机 Release 构建与本地模拟验证，尚未接入真实裁判系统及机器人。后续联调项目见 `docs/validation.md`。第三方组件许可与来源见 `docs/third-party.md`。

