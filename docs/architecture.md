# 基础版架构

## 构建目标

`rm_protocol` → `rm_core` → `rm_network` / `rm_video` → `rm_services` → `rm_ui` → `RMCustomTerminal`。

职责按照通信、协议、状态、视频和界面分离。UI 不直接调用 socket 或解码器。

## 线程与数据流

- 主线程：Qt 界面、StateStore、CommandService、InputService、16 ms 界面刷新定时器。
- Network 线程：QMqttClient 和 QUdpSocket，Qt 事件循环驱动；断线重连、补订阅、发送检查。
- Video 线程：每 2 ms 从有界接收邮箱取数据，重组并解码，将最新 QImage 放入共享邮箱。

UDP 接收队列上限为 4 MiB / 4096 包。超限会清队列并要求解码重新同步。重组缓存上限为 8 帧、16 MiB，单帧上限为 8 MiB。UI 每次只获取最新画面，不积压逐帧信号。

网络状态和 MQTT 消息通过 Qt queued signals 传到主线程。指令带连接代次，网络线程再次检查代次、参数和频率，不缓存离线指令。

## 生命周期

ApplicationController 创建并移动工作对象到后台线程，在连接操作时启动工作，在断开或退出时停止 socket、定时器和解码器，再等待线程退出。Qt 对象在其所属线程释放。

## 恢复

- MQTT 断开后使用配置的间隔重新连接并订阅。
- UDP 未绑定成功会显示具体地址与错误，不自动修改网卡。
- 分片缺失或编码帧编号跳跃时，清理解码同步；缓存参数集，等待可恢复随机访问帧。
- 长时间断流会重建解码器，重新获取参数集。
- 状态按 Topic 和消息字段存在性管理；接收时间用于新鲜度判断，不宣称完整端到端延迟。

## 扩展位置

新增消息先维护 `proto/rm2027.proto`，再增加 Topic 和协议路由。新增发送业务进入 CommandService，新增展示进入 UI。机器人自定义数据内容需要双方单独约定；基础版不内置额外图传格式或全兵种业务。

