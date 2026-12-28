# 第三方组件

本工程使用原始组件，没有将参考客户端的整套源码复制进来。

| 组件 | 本机版本 | 来源 |
| --- | --- | --- |
| Qt Base | 6.8.3 | https://download.qt.io/ ，通过 aqtinstall 获取官方包 |
| Qt MQTT | 6.8.3 | https://github.com/qt/qtmqtt/tree/v6.8.3 ，本地 MSVC 构建 |
| Protobuf | 3.20.3 | https://github.com/protocolbuffers/protobuf/tree/v3.20.3 ，本地静态构建 |
| FFmpeg | n8.1 LGPL shared 构建 | https://github.com/BtbN/FFmpeg-Builds/releases |

Qt Base 使用其随附许可；Qt MQTT 开源许可为 GPL-3.0-only，另有商业许可，不能将它误认为与 Qt Base 相同的 LGPL 条款。Protobuf 是 BSD 风格许可。使用的 FFmpeg 包为 LGPL shared 构建。项目没有替用户指定自有源码的发布许可；若对外分发，应据实际使用的第三方许可确定发布方式。

发布目录保留可取得的许可文本及本来源说明。Qt MQTT 源码保留在 `.deps/qtmqtt-6.8.3`，Protobuf 在 `.deps/protobuf-3.20.3`；依赖未修改源码。

