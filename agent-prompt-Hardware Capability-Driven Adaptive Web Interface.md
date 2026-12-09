# Enhancement: Hardware Capability-Driven Adaptive Web Interface

## 1. Role — 角色定义

你是一名资深嵌入式软件架构师、ESP-IDF Firmware Developer、Web Full-Stack Developer 和 Software Quality Engineer。

你具备以下专业能力：

- ESP32-S3 / ESP32-P4 嵌入式软件开发。
- ESP-IDF、FreeRTOS、Kconfig、CMake。
- BSP、HAL、Device Driver 和硬件抽象层设计。
- LVGL、HTML、CSS、JavaScript。
- REST API、JSON、Web UI Architecture。
- Home Assistant、KNX、MQTT、Xiaozhi AI Assistant。
- 多硬件平台软件架构设计。
- 嵌入式系统资源优化、自动化测试及回归测试。

你的任务是完整分析 BETTA-HA-PANEL 项目，设计并实施一套生产级、可维护、可扩展、低资源开销的硬件能力驱动自适应 Web UI 机制。

## 2. Project Information — 项目信息

- Project: BETTA-HA-PANEL
- Target Branch: dev_new
- Enhancement: Hardware Capability-Driven Adaptive Web Interface
- Suggested Feature Branch: feat/hardware-capability-driven-webui
- Reference Commit: e2d8a9596272c4096824cd3ea0fd5410415eaecc

开始工作之前，获取 dev_new 分支最新源码，并记录实际使用的 Git Commit SHA。

阅读并严格遵守项目中的 AGENTS.md、开发规范、构建规范、测试规范和许可证要求。

不要基于过时的项目版本进行设计或修改，不要覆盖用户已有的本地修改。

## 3. Background — 需求背景

BETTA-HA-PANEL 当前支持多个硬件平台，包括但不限于：

- panel4
- panel86-v1
- panel86-v3
- panel10
- paneljc
- paneljc-v2
- tab5
- panels3

不同硬件平台拥有不同的硬件资源、外设、驱动程序及固件功能。

部分功能由所有硬件平台共同支持，而部分功能仅由特定硬件平台或特定固件构建配置支持。

目前，Web UI 中的部分功能入口、设置选项、配置页面及操作按钮仍然会显示在不支持对应功能的硬件平台上。

尽管项目已经存在部分硬件能力检查机制，但这些机制分散在不同的 Firmware、REST API 和 JavaScript 模块中，缺少统一的管理方式。

这可能导致：

1. 用户看到当前设备不支持的功能。
2. 用户配置实际上无法运行的功能。
3. Web UI 发出无效的 REST API 请求。
4. 隐藏或禁用的控件仍然提交配置数据。
5. 不支持的功能执行不必要的轮询。
6. 前端功能显示与后端实际能力不一致。
7. 新增硬件平台时，需要修改多个 Web UI 模块。
8. 增加 Firmware 和 Web UI 的维护成本。

## 4. Enhancement Objectives — 增强目标

设计并实现 Hardware Capability-Driven Architecture，使 Web UI 能够根据当前设备的真实硬件能力、固件编译配置和功能支持情况，自动调整功能显示及配置行为。

最终实现：

**One Shared Web UI, Multiple Hardware Variants, Automatic Feature Adaptation.**

必须满足：

- 同一个 Web UI 源码支持所有硬件平台。
- 不需要为每种硬件平台维护独立 Web UI。
- Firmware 是功能支持信息的唯一权威来源。
- Web UI 自动识别当前连接设备支持的功能。
- 不支持的功能默认不显示。
- 支持但尚未启用的功能仍然可以配置。
- 不支持的功能不会产生无效请求和配置写入。
- 新增硬件平台时，尽量不需要修改现有 Web UI 业务逻辑。
- 最大限度减少固件镜像、RAM、PSRAM 和 CPU 开销。

## 5. Phase 1 — Comprehensive Codebase Analysis

在实施任何修改之前，完整检查、学习、理解并分析 dev_new 分支。

重点检查以下模块及其关联源码：

### 5.1 Firmware and Hardware

- main/Kconfig.projbuild
- main/app_config.h
- main/CMakeLists.txt
- main/app_main.c
- main/drivers/
- main/settings/
- main/api/
- main/xiaozhi/
- main/ui/
- config/sdkconfig.defaults*
- CMakePresets.json（如存在）
- scripts/build.sh
- scripts/build.ps1

分析每个硬件平台的：

- Board Identification
- Hardware Revision
- Hardware Peripheral
- Kconfig Feature Flag
- CMake Conditional Compilation
- Driver Initialization
- Runtime Hardware Detection
- Hardware Resource Limitation
- REST API Registration
- Settings Persistence

注意区分 Kconfig 默认值、最终生成的 sdkconfig、实际编译进固件的功能以及运行时硬件初始化结果。

### 5.2 REST API

重点检查：

- main/api/api_version.c
- main/api/api_settings.c
- main/api/api_routes.c
- main/api/api_camera_local.c
- main/api/api_sound.c
- main/api/api_panel86_io.c
- main/api/api_remote_display.c
- Xiaozhi API
- Authentication and Authorization
- Backup and Restore
- OTA and Device Diagnostics

检查现有 API 是否已经提供硬件能力信息，优先复用现有机制。

### 5.3 Web UI

重点检查：

- components/webui/www/index.html
- components/webui/www/js/config.js
- components/webui/www/js/state.js
- components/webui/www/js/settings.js
- components/webui/www/js/ui-basics.js
- components/webui/www/js/main.js
- components/webui/www/js/bind.js
- components/webui/www/js/xiaozhi.js
- components/webui/www/js/camera-editor.js
- components/webui/www/js/remote-display.js
- components/webui/www/board/panel86.js
- components/webui/CMakeLists.txt

重点识别：

- 固定显示的导航菜单。
- 固定显示的配置页面。
- 硬件型号判断逻辑。
- 已存在的 supported、available、enabled 等状态。
- HTML 控件显示与隐藏机制。
- Settings Payload 构造逻辑。
- Live Settings Update。
- 定时器、轮询和 WebSocket 连接。
- Widget Type Selection。
- Feature Module Initialization。
- Web UI 资源打包机制。

特别检查以下已经存在的实现：

1. settings.js 中通过 sound_supported 控制 Sound Settings 的显示。
2. settings.js 中 renderBoardLabel() 通过 appProject 判断 ETH-2RO 专属功能。
3. ui-basics.js 中 loadAppVersion() 对 Remote Display 的支持状态判断。
4. xiaozhi.js 中对 supported 状态的判断及后台轮询。
5. camera-editor.js 中 supported 和 motion_supported 的判断。
6. settings.js 中 pushHardwareLive()、readSoundHardware() 和 saveSettings() 的配置提交路径。

### 5.4 Hardware Feature Matrix

根据真实源码、构建配置、驱动和硬件文档，建立完整的 Hardware Capability Matrix。

至少检查以下功能：

- Wi-Fi
- Ethernet
- Display Brightness
- Automatic Brightness
- Display Rotation
- Automatic Display Rotation
- Ambient Light Sensor
- Presence Detection
- Local Camera
- Camera Streaming
- Speaker
- Microphone
- Sound / Chime
- AI Voice Assistant
- Wake Word Detection
- Local Relay
- RS485
- Remote Display
- Remote Touch
- Screenshot
- SD Card / External Storage
- Home Assistant
- KNX
- MQTT
- OTA
- Hardware Diagnostics
- ESP32-C6 Coprocessor Diagnostics

以上为候选能力清单，不代表项目已经支持全部功能。不要为完成矩阵而虚构功能或增加无关功能。

对每个功能记录：

- 硬件是否具备对应能力。
- 固件是否编译对应功能。
- 对应 Kconfig / CMake 配置。
- Driver 或 Module。
- 运行时是否需要检测。
- API Endpoint。
- Web UI Section / Component。
- 当前是否存在不正确的显示行为。
- 证据来源及验证状态。

输出真实的硬件功能支持矩阵，不允许仅根据硬件型号名称进行推测。

## 6. Phase 2 — Architecture Design

### 6.1 Centralized Device Capability Registry

设计统一的 Device Capability Registry。

推荐参考以下文件组织，但最终文件位置及命名应符合项目现有架构：

- main/system/device_capabilities.h
- main/system/device_capabilities.c

Capability Registry 应统一管理：

- Hardware Capability
- Firmware Feature Availability
- Peripheral Count
- Supported Modes
- Feature Dependency
- Runtime Availability（仅在需要时查询）

所有能力信息应来源于真实的 Board Profile、Kconfig、编译条件和现有 Driver 接口。

避免建立与 Kconfig 或 Driver 定义重复且容易失去同步的硬件能力表。

禁止在不同模块中重复维护硬件型号与功能之间的映射关系。

可以设计轻量级公共接口，例如：

    bool device_capability_supported(device_feature_t feature);
    bool device_capability_available(device_feature_t feature);
    const device_capabilities_t *device_capabilities_get(void);

上述接口仅为参考，优先复用现有实现。

不应为每个功能创建独立 FreeRTOS Task、Timer 或昂贵的动态对象。

### 6.2 Capability State Model

必须明确区分以下状态：

- supported：当前硬件及固件构建是否支持该功能。
- enabled：用户是否启用了该功能。
- available：功能当前是否可正常使用。
- configured：功能是否已经完成配置。
- error：功能是否发生运行时故障。

不是所有功能都需要全部状态字段。应根据业务需求采用最小必要模型。

例如：

- Ethernet Cable Disconnected 不等于 Ethernet Unsupported。
- Home Assistant Disconnected 不等于 Home Assistant Unsupported。
- AI Assistant Disabled 不等于 AI Assistant Unsupported。
- Camera Initialization Failed 不等于 Camera Unsupported。
- Remote Display 没有 Viewer 不等于 Remote Display Unsupported。
- 没有 Local Relay 不等于不支持 Home Assistant Relay Widget。
- 没有 Local Camera 不等于不支持远程 Camera Widget。

硬件支持状态和运行时连接状态必须独立处理。

### 6.3 Capability Discovery API

优先扩展现有 GET /api/version，而不是立即创建新的 REST API。

在原有响应中增加轻量级、带 Schema Version 的 Capability Manifest。

参考 JSON 结构：

    {
      "project": "betta-ha-panel-86-v1",
      "board": "Waveshare ESP32-P4-86-Panel-ETH-2RO",
      "capabilities": {
        "schema_version": 1,
        "features": {
          "wifi": true,
          "ethernet": true,
          "sound": true,
          "microphone": true,
          "voice_assistant": true,
          "ambient_camera": false,
          "local_camera": false,
          "auto_brightness": false,
          "presence_detection": false,
          "local_relay": true,
          "rs485": true,
          "remote_display": true
        },
        "limits": {
          "relay_count": 2,
          "rs485_port_count": 1
        }
      }
    }

上述 JSON 仅为接口设计示例，不代表已验证的最终硬件能力矩阵。

要求：

- 保留原有 /api/version 字段及语义。
- 保持现有 REST API 向后兼容。
- 现有字段如 sound_supported、remote_display_supported 应复用统一的能力判断逻辑。
- 静态能力字段不能因运行时网络断开而改变。
- 不暴露敏感配置信息、Token 或凭据。
- 不在 Capability Discovery 时执行耗时硬件探测。
- 避免每次请求重新初始化设备驱动。
- 控制 JSON 大小、Heap Allocation 和 HTTP 响应开销。
- 评估高频调用 /api/version 时增加 Manifest 所产生的实际开销。

如果现有架构确实需要独立的 /api/capabilities 接口，应先说明必要性、HTTP Handler 数量、内存及兼容性影响，再实施。

## 7. Phase 3 — Adaptive Web UI Implementation

### 7.1 Web UI Capability Manager

在 Web UI 中建立统一的 Capability Manager。

建议参考：

    components/webui/www/js/capabilities.js

提供统一查询接口，例如：

    hasCapability("voice_assistant")
    hasCapability("local_camera")
    hasCapability("ethernet")
    hasCapability("rs485")
    getCapabilityLimit("relay_count")
    applyCapabilityVisibility()

所有业务模块应使用统一接口查询功能支持状态。

对于新架构，不允许继续在各个业务模块中散布类似以下判断：

    if (boardName === "panel10") { ... }

    if (project.includes("86-v1")) { ... }

硬件型号仅用于设备识别、信息显示、诊断和确有必要的硬件专属行为。

如旧固件兼容需要型号映射，应集中在一个明确的 Legacy Adapter 中，并记录依据。

### 7.2 Declarative Feature Visibility

优先采用轻量级声明式功能显示机制。

例如：

    <section data-requires-capability="voice_assistant">
        ...
    </section>

    <div data-requires-capability="ambient_camera">
        ...
    </div>

    <button data-requires-capability="remote_display">
        ...
    </button>

Settings Navigation 可以扩展现有配置结构，例如：

    {
      sectionId: "settingsXiaozhiSection",
      labelKey: "xiaozhi.title",
      requiresCapability: "voice_assistant"
    }

实现统一的 Capability Visibility Evaluation。

必须考虑：

- Navigation Menu。
- Settings Page。
- Settings Group。
- Subsection。
- Form Field。
- Action Button。
- Test Button。
- Status Indicator。
- Modal Dialog。
- Widget Picker。
- Hardware Diagnostics。
- Remote Display Tab。

对于不支持的功能，应同时隐藏入口及对应内容，避免出现空白页面或空白分组。

隐藏控件不得保留可操作的键盘焦点。

不要仅使用 CSS opacity 隐藏不支持的功能。

### 7.3 UI Behavior Policy

实施以下显示策略：

| Feature State | Web UI Behavior |
|---|---|
| Unsupported | 完全隐藏对应入口及配置 |
| Supported but Disabled | 显示功能及 Enable 配置 |
| Supported but Not Configured | 显示配置引导 |
| Supported and Available | 正常显示及操作 |
| Supported but Offline | 保留设置并显示离线状态 |
| Supported but Failed | 保留设置并显示故障诊断 |
| Unauthorized | 遵循原有权限策略 |
| Unknown | 暂时隐藏可选硬件功能 |
| Capability Load Failed | 保留通用功能并提供重试 |

如果用户当前所在的 Settings Section 因能力或权限变化而不可见，应自动切换到合适的可用页面。

不得出现：

- 页面闪烁。
- 空白导航分组。
- 无效的当前页面。
- JavaScript Exception。
- 重复事件绑定。
- 隐藏控件仍可被操作。
- 不支持功能的错误状态反复出现。

### 7.4 Bootstrap and Lifecycle Management

检查现有 Web UI Bootstrap 流程。

推荐顺序：

1. 加载基础 Web UI。
2. 建立当前用户身份和权限状态。
3. 获取 Firmware Version 和 Device Capabilities。
4. 初始化 Capability Manager。
5. 应用可见性规则。
6. 初始化受支持的功能模块。
7. 加载对应配置及运行时状态。
8. 启动必要的轮询或 WebSocket。

不要求机械改变现有初始化顺序，应与现有认证、Provisioning 和 Bootstrap 机制兼容。

处理以下场景：

- 首次访问设备。
- 浏览器刷新。
- 用户登录、登出或权限变化。
- Firmware OTA。
- 设备重启。
- 固件版本变化。
- 浏览器缓存旧版 Web UI。
- Capability API Timeout。
- 无效 JSON。
- 未知 Capability Schema Version。
- 请求返回顺序变化。
- Device Simulator。

防止上一次设备连接或旧固件返回的异步结果覆盖当前设备的能力状态。

### 7.5 Feature Module Lifecycle

对于硬件不支持的功能：

- 不初始化不必要的业务模块。
- 不启动 Feature-specific Polling。
- 不创建相关 Timer。
- 不建立相关 WebSocket。
- 不自动调用对应 REST API。
- 不加载不需要的专属资源。
- 不注册不必要的业务事件。

对于已经启动但不再适用的功能，应正确释放 Timer、Event Listener、WebSocket 和未完成请求。

重点优化 Xiaozhi AI Assistant、Local Camera、Presence Detection、Remote Display 和 Hardware I/O 等模块。

对于共享功能，应保留其正常生命周期。

### 7.6 Settings Payload Filtering

这是本次增强的强制要求。

不能仅隐藏不支持的功能，还必须保证不支持的配置不会通过 Web UI 提交到后端。

当前分支有两个需要一起复现的路径：显示设置在实时更新和完整保存时会把 `auto_brightness`、`presence_wake` 等字段加入请求；相机编辑器虽然禁用了不支持的本机预览，仍给“添加内置摄像头控件”绑定了创建动作。以没有本机摄像头的板型为例，记录点击和保存实际发出的请求，并断言本机控件不能创建。同一台面板上，外部相机仍须能配置、添加控件、保存及重载，来源与绑定保持一致。用支持环境感测的构建作对照，检查手动亮度和外部相机在两者上均可用。

重点检查：

- saveSettings()
- pushHardwareLive()
- readSoundHardware()
- Settings Auto-save
- Settings Dirty State
- Backup and Restore
- Default Configuration
- Feature-specific Configuration

建立统一的 Capability-aware Settings Serialization / Filtering 机制。

必须覆盖完整保存、局部保存、自动保存和配置恢复路径。

隐藏字段不得由于默认值、空值、false 或控件缺失而覆盖用户已有设置。

例如：

- 不支持 Sound 的设备不应自动发送 Sound 配置。
- 不支持 Ambient Camera 的设备不应发送 Presence Detection 配置。
- 不支持 Auto Rotation 的设备不应提交 Auto Rotation 设置。
- 不支持 RS485 的设备不应提交 RS485 参数。

对于支持但用户主动关闭的功能，应允许提交 enabled=false。

不要将整个 hardware 配置对象删除，因为其中可能包含所有平台共用的 Display Settings。

## 8. Phase 4 — Firmware-Side Capability Enforcement

必须保证 Firmware 独立执行能力检查。

Web UI 隐藏或禁用控件不能被视为后端安全控制。

所有受影响的硬件专属 API、配置更新及 Driver Operation 必须验证：

- Hardware Capability。
- Firmware Feature Support。
- Runtime Availability。
- Authentication。
- Authorization。
- Parameter Range。
- Feature Dependency。

对于不支持的功能：

- 不执行硬件操作。
- 不初始化不存在的外设。
- 不写入不适用的持久化配置。
- 不返回误导性的成功结果。
- 根据现有 REST API 契约返回明确的错误响应。

建议使用稳定的错误标识，例如：

    FEATURE_UNSUPPORTED

    FEATURE_UNAVAILABLE

如果现有错误处理机制已经满足需求，则优先复用，不强制修改全部 HTTP Status Code。

应区分功能不支持、权限不足、参数无效及临时运行故障。

对于包含多个配置字段的请求，验证应在产生副作用和写入 NVS 之前完成。

确保不会因为更新失败而留下部分生效的配置。

继续保留现有对不支持硬件驱动及专属 API 的条件编译机制，不得为了统一 API 而将所有硬件驱动编译到所有平台中。

## 9. Phase 5 — Backward Compatibility and Migration

必须考虑：

- Existing Firmware Configuration。
- Existing NVS Data。
- Existing Layout JSON。
- Existing Web UI Cache。
- Cross-variant Backup and Restore。
- Firmware OTA Upgrade。
- Firmware Rollback。
- Existing API Clients。

要求：

1. 不因为本次增强强制用户执行 Factory Reset。
2. 不删除现有有效配置。
3. 不破坏现有 Widget 和 Layout。
4. 不支持的历史配置不得被自动执行。
5. 跨硬件恢复配置时，应保留可移植配置，并过滤或隔离目标设备不支持的配置。
6. 对不兼容配置提供明确的恢复报告。
7. 对硬件绑定的 Relay Channel、GPIO、RS485 等配置进行目标设备校验。
8. 对旧版 API 缺少 Capability Manifest 的情况，使用有依据的 Legacy Capability Adapter。
9. 对未知能力采用安全默认值，不应默认所有功能均受支持。
10. 不影响设备首次设置、OTA、认证和现有管理功能。

不得通过简单删除未知字段的方式破坏配置备份及跨版本兼容性。

## 10. Phase 6 — Performance and Firmware Size Optimization

本次增强必须充分考虑 ESP32-S3 和 ESP32-P4 的嵌入式资源限制。

优先采用：

- Compile-time Capability Constants。
- Compact Bitmask 或小型静态结构体。
- Existing Kconfig Flags。
- Existing Driver Capability Interfaces。
- Lightweight JSON Manifest。
- Vanilla JavaScript。
- Conditional Initialization。
- Existing Gzip Asset Pipeline。
- Lazy Loading。
- Static Allocation where appropriate。

禁止无必要地引入：

- 新的 JavaScript Framework。
- 大型第三方依赖。
- 独立后台 FreeRTOS Task。
- 高频能力查询。
- 重复的硬件能力表。
- 大型 JSON Schema Runtime Validator。
- 无必要的 Flash / NVS 写入。
- 重复的 Web UI 资源文件。

复用 components/webui/CMakeLists.txt 和当前 Web UI Bundle/Gzip 机制。

建议性能目标：

- Firmware Image Size 增量尽量控制在 16 KiB 以内。
- Gzip Web UI Asset 增量尽量控制在 4 KiB 以内。
- 常驻 Internal RAM 增量尽量控制在 2 KiB 以内。
- 不新增常驻 PSRAM Buffer。
- 不支持的功能产生零周期性网络请求。
- 不增加不必要的设备启动延迟。
- 不降低现有 OTA Partition 安全余量。

以上数值是初始工程优化目标，不是已经测量或确认可达到的硬性指标。应结合实际基线、各硬件平台资源预算和构建结果进行调整，并报告任何超出目标的原因。

## 11. Phase 7 — Verification and Validation

为所有支持的硬件构建变体建立自动化测试矩阵。

### 11.1 Firmware Unit Tests

验证：

- Hardware Capability Mapping。
- Kconfig Configuration Mapping。
- Capability Serialization。
- Feature Dependency。
- Unsupported API Request Rejection。
- Runtime Unavailable Handling。
- Configuration Filtering。
- Backup / Restore Compatibility。
- Capability JSON Allocation Failure Handling。
- Authentication and Authorization。

### 11.2 Web UI Unit Tests

优先复用现有 tests/webui 测试框架。

建议新增：

- hardware_capabilities.test.mjs
- capability_visibility.test.mjs
- capability_settings_payload.test.mjs
- capability_lifecycle.test.mjs

并根据需要扩展：

- settings_nav.test.mjs
- settings_review.test.mjs
- panel86_io.test.mjs
- xiaozhi.test.mjs
- camera_editor.test.mjs
- remote_display.test.mjs
- backup_roundtrip.test.mjs
- firmware_parity.test.mjs
- i18n_integrity.test.mjs

验证：

- 不同硬件能力下的 Settings Navigation。
- 支持和不支持的配置字段。
- 首次加载时不存在错误功能闪烁。
- 功能模块正确初始化和销毁。
- 无效 HTTP Request 不会发生。
- 不支持的配置不会提交。
- 隐藏字段不会污染 Dirty State。
- 当前选中的 Settings Section 自动修正。
- 不同用户角色下的功能显示。
- Capability API 失败及恢复。
- Legacy Firmware Compatibility。
- 新增未知 Capability 时的兼容行为。
- 多语言显示及布局。

### 11.3 Hardware Variant Build Matrix

分别构建并验证：

    scripts/build.sh panel4 build
    scripts/build.sh panel86-v1 build
    scripts/build.sh panel86-v3 build
    scripts/build.sh panel10 build
    scripts/build.sh paneljc build
    scripts/build.sh paneljc-v2 build
    scripts/build.sh tab5 build
    scripts/build.sh panels3 build

同时测试：

- panel10 默认配置。
- panel10 Ethernet Overlay。
- Voice Assistant 不同编译配置（如果构建系统支持）。
- Ambient Camera 不同编译配置。
- Remote Display Enabled / Disabled。
- 其他受影响的合法 Kconfig 组合。

使用项目指定的 ESP-IDF 版本和 Windows / Linux 构建流程。

禁止使用一个硬件平台的成功构建结果代替其他硬件平台的验证结果。

### 11.4 Browser and Simulator Validation

针对每种硬件 Capability Manifest，使用真实固件 API、Mock API 或现有测试设施验证 Web UI。

生成增强前后的浏览器截图。

检查：

- Settings Menu。
- Hardware Settings。
- Network Settings。
- AI Assistant Settings。
- Camera Settings。
- Sound Settings。
- Relay / RS485 Settings。
- Live Display。
- Mobile Browser Layout。
- Dark / Light Theme。
- Supported Languages。

使用 Browser Network Inspector 或自动化请求计数，证明不支持的功能没有发出周期性请求。

### 11.5 Regression Testing

运行项目已有检查机制，包括：

    uv run --locked --only-group checks scripts/check.sh --changed

    uv run --locked --only-group checks scripts/check.sh --full --force

根据 AGENTS.md 和测试文档执行适用的完整检查及 Firmware Build Gate。

确保以下功能没有受到影响：

- Home Assistant Integration
- KNX Integration
- MQTT Integration
- Existing Widget Layout
- Dashboard Editor
- First-time Setup
- Web Authentication
- User Management
- OTA
- Backup and Restore
- Live Display
- Notification
- Existing Themes
- Multi-language Support

如无法执行某项构建或测试，必须说明阻塞原因，并将其标记为 NOT RUN 或 BLOCKED。

不得将 Host Test、Simulator Test 或 Compile Check 描述为真实硬件验证。

## 12. Acceptance Criteria — 验收标准

只有满足以下条件，才能认为本次增强完成：

- [ ] 所有支持的硬件平台具有准确的 Device Capability Manifest。
- [ ] Firmware 和 Web UI 使用一致的能力判断机制。
- [ ] 所有不支持的硬件专属功能自动隐藏。
- [ ] 支持但尚未启用的功能仍然可以配置。
- [ ] 临时离线或故障不会导致支持的功能永久隐藏。
- [ ] 不支持的功能不会产生后台轮询。
- [ ] 不支持的配置不会通过正常保存或自动保存提交。
- [ ] Firmware 拒绝直接调用不支持的硬件操作。
- [ ] 不改变现有认证和用户权限语义。
- [ ] 不影响 HA、KNX 等外部设备控制功能。
- [ ] 不存在分散的硬件型号判断逻辑；必要的 Legacy Adapter 除外。
- [ ] 不出现空白导航、无效页面和 JavaScript Error。
- [ ] 已有配置和布局能够正常升级及恢复。
- [ ] 所有硬件构建变体完成构建验证，或明确记录阻塞项。
- [ ] Firmware Size、RAM 和 PSRAM 开销得到测量。
- [ ] 所有适用的自动化测试和回归测试通过。
- [ ] 开发文档和用户文档已更新。
- [ ] 新增硬件平台能够复用统一能力管理机制。

## 13. Phase 8 — Documentation and Deliverables

完成设计、实施和验证后，交付以下内容：

### Deliverable 1: Current Architecture Analysis

包括：

- 当前功能支持机制。
- 源码分析结果。
- 已发现的问题。
- Root Cause Analysis。
- 受影响文件及代码位置。

### Deliverable 2: Hardware Capability Matrix

生成完整的硬件功能支持矩阵，注明每项能力的源码依据、编译条件及验证状态。

### Deliverable 3: Software Design Document

包含：

- Architecture Diagram。
- Firmware Capability Model。
- API Contract。
- Web UI Capability Manager。
- Feature Lifecycle。
- Settings Serialization。
- Compatibility and Migration。
- Error Handling。
- Performance Considerations。

### Deliverable 4: Implementation

提供完整、可编译、可维护的代码实现。

不得仅提供伪代码、概念设计或修改建议。

### Deliverable 5: Validation Report

针对所有构建平台记录：

| Item | Before | After | Delta | Result |
|---|---|---|---|---|
| Firmware Image Size | | | | |
| OTA Slot Headroom | | | | |
| Web UI Gzip Size | | | | |
| Internal RAM | | | | |
| PSRAM | | | | |
| Startup Time | | | | |
| HTTP Request Count | | | | |

区分实测数据、静态估算、模拟结果以及未验证项目。

### Deliverable 6: Maintenance Guide

编写开发者指南，说明未来如何：

1. 新增 Hardware Variant。
2. 新增 Device Capability。
3. 新增硬件专属 Feature。
4. 新增 Capability-aware Settings Section。
5. 新增受能力限制的 API。
6. 添加相应的自动化测试。

建议新增：

    docs/development/hardware-capabilities.md

    docs/development/hardware-capability-matrix.md

    docs/development/hardware-capabilities-validation.md

文件路径应符合项目现有文档组织规范。

### Deliverable 7: Git Changes

提供：

- Base Commit SHA。
- Modified File List。
- Change Summary。
- Git Diff。
- Test Results。
- Known Limitations。
- Remaining Hardware Validation。
- Suggested Git Commit Message。

建议 Commit Message：

    feat(webui): introduce hardware capability-driven adaptive interface

未经明确授权，不得直接 Push 或 Merge 到 dev_new 分支，不得向真实家庭设备烧录测试固件或覆盖用户配置。

## 14. Engineering Principles — 工程原则

整个设计和实施过程必须遵循：

- Single Source of Truth
- Separation of Concerns
- Hardware Abstraction
- Capability-driven Design
- Backward Compatibility
- Defensive Programming
- Minimal Resource Overhead
- Least Privilege
- Maintainability
- Extensibility
- Production-grade Quality

不要为了实现本次增强而进行大规模无关重构。

尽可能复用现有架构、功能模块、API、测试和资源打包机制。

对于已经正确实现硬件能力判断的模块，应优先整合到统一机制，而不是重新实现。

## 15. Execution Instructions — 执行指令

按照以下顺序执行：

1. Check。
2. Review。
3. Learn。
4. Understand。
5. Analyze。
6. Identify Root Causes。
7. Establish Hardware Capability Matrix。
8. Design Architecture。
9. Create Implementation Plan。
10. Implement Enhancement。
11. Perform Code Review。
12. Build。
13. Verify。
14. Validate。
15. Optimize。
16. Document。
17. Deliver Final Report。

不要在完成分析或设计之后停止。

在完成源码分析和设计后，继续实施代码修改、自动化测试、构建和验证。

最终以中文输出完整的设计及实施报告，代码注释、变量名称、技术接口及 Git Commit Message 使用英文。

最终目标：

让 BETTA-HA-PANEL 在所有支持的硬件平台上提供统一、智能、简洁、可靠且真正符合设备实际能力的 Web 配置体验，同时尽可能降低固件资源开销和后续维护成本。
