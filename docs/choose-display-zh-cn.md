<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# 面板选型指南

[English](choose-display.md)

先确认设备型号、显示屏版本和芯片版本，再选择固件。以下对照覆盖 v0.9.2 维护的九种默认配置，
不代表当前已发布的下载清单。请查阅对应设备指南确认版本和 USB 接口，再按[安装与初次设置](getting-started.md)操作。

## 固件与硬件功能

**默认开／默认关**表示功能已包含在默认固件中，BETTA 的默认设置分别为开启／关闭。
**可选编译**表示需要另行构建固件并添置硬件。**—**表示该固件不提供此功能。

| 固件／设备 | 显示尺寸与分辨率 | AI 语音 | 内置摄像头 | 自动亮度 | 以太网 | 继电器／RS485 |
| --- | --- | --- | --- | --- | --- | --- |
| [`panels3-ws4` · Waveshare ESP32-S3-Touch-LCD-4 触摸版](hardware/panels3-ws4.md) | 4 英寸 · 480 × 480 | — | — | — | — | — |
| [`panels3` · Guition ESP32-S3-4848S040](hardware/panels3.md) | 4 英寸 · 480 × 480 | — | — | — | — | — |
| [`panel4` · Waveshare LCD-4B](hardware/panel4.md) | 4 英寸 · 720 × 720 | — | — | — | — | — |
| [`panel86-v1` · Waveshare ETH-2RO，P4 v1.x](hardware/panel86.md) | 4 英寸 · 720 × 720 | 默认关 | — | — | 板载 IP101 | 2 路／1 个原始字节接口 |
| [`panel86-v3` · Waveshare ETH-2RO，P4 v3.x](hardware/panel86.md) | 4 英寸 · 720 × 720 | 默认关 | — | — | 板载 IP101 | 2 路／1 个原始字节接口 |
| [`tab5` · M5Stack Tab5](hardware/tab5.md) | 5 英寸 · 1280 × 720／720 × 1280 | — | 仅感知 | 默认关 | — | — |
| [`panel10` · Waveshare LCD-X，P4 v3.x](hardware/panel10.md) | 10.1 英寸 · 1280 × 800 | 默认关 | 感知；JPEG/MJPEG 默认关 | 默认关 | 可选编译＋外接 IP101 | — |
| [`paneljc` · Guition JC8012P4A1 初版屏](hardware/paneljc.md) | 10.1 英寸 · 1280 × 800 | — | 仅感知 | 默认开 | — | — |
| [`paneljc-v2` · Guition JC8012P4A1 V2 屏](hardware/paneljc.md) | 10.1 英寸 · 1280 × 800 | — | 仅感知 | 默认开 | — | — |

上表为整屏分辨率；顶部状态栏和底部导航栏合计占 120 像素高。Tab5 默认启用自动旋转。
两种 JC 固件均要求 v3 之前的 P4 芯片；V2 是显示屏版本，不是芯片版本。独立版 LCD-4B 也要求 v3 之前的 P4 芯片。
两种 ETH-2RO 默认固件均支持板载有线网口，实际联网仍需链路接通并取得 DHCP 地址。

摄像头感知用于环境光和接近检测，不等于视频输出。自动亮度和接近唤醒在两种 JC 配置上默认开启，
在 Tab5 和 LCD-X 上默认关闭。只有 LCD-X 的默认固件包含可单独启用的[内置 JPEG/MJPEG 输出](cameras.md)。
九种配置都支持手动亮度、调暗和夜间模式。[提示音](notifications.md#sound)不是 AI 语音；
LCD-4B、ETH-2RO 和 Tab5 支持提示音。

## 九种配置共有的功能

**以下功能在九种默认固件中均已包含。** 功能已包含不代表已配置、已开启或当前可用。

| 功能 | 设置与限制 |
| --- | --- |
| [Home Assistant](home-assistant.md)（HA） | 配置 HA 连接后使用实体 Widget；其他用途不强制依赖 HA。 |
| [KNXnet/IP](knx.md) | 默认关闭；启用 Routing 并配置通信对象。不经 HA 转发，也不直接连接 KNX TP 总线。 |
| [MQTT](notifications.md) | 按需配置 Broker，用于通知和固件支持的面板命令。 |
| [外部摄像头](cameras.md#saved-cameras) | 添加 HA 摄像头或 HTTP(S) JPEG 源，再绑定到摄像头 Widget。直连 JPEG 源不依赖 HA。 |
| [Live Display](editor.md#live-display) | 浏览器实时镜像，连接后默认为只读；远程触控需要相应权限并手动开启。面板忙碌或内存不足时可能暂不可用。 |
| [OTA 固件更新](getting-started.md) | 使用同一配置且匹配分区表的 OTA 镜像。自动更新需手动启用；更换分区表时须通过 USB 安装。 |

## 验证范围

**实机验证**仅指所列设备和固件上完成的项目。**仅软件验证**指构建、主机、模拟器或浏览器检查，
不能代替实机测试。USB 写入后应用分区显示 `valid`，不等于验证过 OTA 上传或回滚。

- `panels3-ws4` — 一块触摸版已完成 [USB 首次安装和 V2/V3 识别](development/panels3-ws4-com29-validation.md)。
  区分 V2 和 V3 需[查看背面丝印](hardware/panels3-ws4.md#revisions)。与同尺寸的 Guition 固件不通用。
- `panels3` — **实机验证：**屏幕、触控和局域网编辑器。2026-12-09 验证了
  [硬件自适应设置、外部摄像头源配置和 Widget 绑定](development/hardware-capabilities-validation.md#guition-com26-board-check-2026-12-09)，
  未测试实时取图。[复测](development/hardware-capabilities-validation.md#guition-com26-brightness-save-order-2026-12-09)
  确认手动亮度在自动保存、立即保存和重载后正确保留。另有[实时镜像](development/panels3-live-display-validation.md)和
  [匹配镜像的 OTA 上传](hardware/panels3.md#page-visibility-and-clock-ota-trial)记录，未证实回滚。
- `panel4` — **实机验证：**[P4 v1.3 LCD-4B](hardware/panel4.md#validation-status-and-next-checks)的显示、触控、
  Wi-Fi 和仪表盘。提示音驱动/API 已检查，未确认实际发声。
- `panel86-v1` — **实机验证：**一台 P4 v1.3 的 [JD9365DA 显示和触控](development/panel86-jd9365da-validation.md)、有线 DHCP，
  以及 [2026-12-03](development/panel86-voice-validation.md) 的有线语音对话、唤醒、可听到的语音打断和待机提示音。
  [KNX 测试对端反馈](development/panel86-knx-layout-validation.md)在有线重连后恢复，未测试真实执行器。
  [I/O 测试](development/panel86-io-network-acceptance.md)验证了继电器指令和本机 RS485 发送受理，未测触点通断或独立对端回复。
- `panel86-v3` — **仅软件验证：**独立的 v3.x 构建与主机检查；显示、有线 I/O 和音频仍需对应实机验证。
- `tab5` — **实机验证：**2026-10-05 的一台 [ST7121/P4 v1.3](hardware/tab5.md#validation-status-and-next-checks)，
  完成显示、触控、环境光读数和提示音检查；接近唤醒和更广泛的标定未测试。
- `panel10` — **实机验证：**一台 [LCD-X v3.2](hardware/panel10.md#validation-status-and-next-checks)在有明确范围的试验中
  验证了显示、触控、Wi-Fi/HA、Live Display 查看、基础摄像头亮度与接近感知，以及语音。
  内置 JPEG/MJPEG 输出和可选以太网构建仅有软件验证。
- `paneljc` — **实机验证：**[初版 JC 屏](hardware/paneljc.md#validation-status-and-next-checks)的显示、触控、Wi-Fi 和仪表盘。
- `paneljc-v2` — **仅软件验证：**已有 V2 构建及本地检查，无实机试验；初版屏结果不适用于 V2。

## 按使用场景选型

- **低成本智能家居：**如果当地价格更低，可选 GT911 电容触控版 `panels3`，做支持 HA、KNX Routing 或 MQTT 的
  紧凑 Wi-Fi 面板。它最多五页，仪表盘区域为 480 × 360。需要更大的方形布局空间时，可选兼容的 LCD-4B。
  两者均不提供 AI 语音或摄像头自动亮度。
- **KNX 有线控制：**选芯片版本匹配的 ETH-2RO；v1.3 的有线实测证据更多。配合支持 Routing 的 KNX/IP 路由器，
  确保局域网允许组播。这里支持 KNXnet/IP Routing，不支持 Tunneling、KNX Secure 或直接接入总线。
  两路本地继电器与 KNX 对象分开；RS485 只收发原始字节，固件未提供此接口的 Modbus RTU 协议栈。
- **AI 语音控制：**紧凑型有线面板可选 ETH-2RO v1.x（已有 v1.3 音频记录），大屏可选 LCD-X。
  ETH-2RO 需确认已接扬声器。[小智服务](xiaozhi-ai.md)需要联网、配对和手动开启，语音唤醒另有开关。
  ETH-2RO v3.x 音频仍未实机验证。
- **大屏综合控制：**要 10.1 英寸面板和默认环境光／接近感知，可选初版 JC；需要 AI 语音或内置摄像头画面则选
  LCD-X。LCD-X 有线网络需要[可选固件与外接 IP101 PHY](development/build.md#panel10-ethernet)，不支持用 USB 网卡代替。
  购买 JC V2 前确认显示屏和芯片的组合。

## 功能依据

[硬件自适应设置](development/hardware-capabilities.md)说明只读 `/api/version` 能力清单与运行固件的关系。
清单描述板级支持，不代表已取得有线地址、摄像头已就绪或已完成实机测试。集成和 OTA 则是九种配置的通用功能。

[CPU、内存和渲染](hardware/resources.md) · [Flash 分区与存储](hardware/storage.md) ·
[摄像头与提示音](hardware/peripherals.md) · [构建与恢复](development.md)
