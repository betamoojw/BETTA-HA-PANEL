# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Ordered bench procedures. Chinese strings are operator prompts and report labels."""
from dataclasses import dataclass

BASE = "0e1b7a2097d401ef25bea89ebf930dcc6dec7660"
PROJECTS = {
    "panels3": "-s3", "panels3-ws4": "-s3-ws4", "panel4": "", "paneljc": "-jc", "paneljc-v2": "-jc-v2",
    "tab5": "-tab5", "panel86-v1": "-86-v1", "panel86-v3": "-86-v3",
    "panel10": "-10.1", "panel10-ip101": "-10.1",
}
NATIVE_WIFI = {"panels3", "panels3-ws4"}
RELAYS = {"panel86-v1", "panel86-v3"}
WIRED = RELAYS | {"panel10-ip101"}
INTERFACES = ("wifi", "ethernet")
FIELDS = ("ip", "netmask", "gateway", "dns1", "dns2")
SERVICES = {"FAILOVER", "NOLEASE"}
TIMED = {"TIMEOUT", "BROWSER"}


@dataclass(frozen=True)
class Step:
    name: str
    via: str
    action: str


@dataclass(frozen=True)
class Case:
    title: str
    steps: tuple
    witness: tuple = ()
    wired: bool = False


def cycle(interface):
    title = "Wi-Fi" if interface == "wifi" else "Ethernet"
    fixed = interface + "_static"
    return Case(title + " 地址切换、持久化与 DNS 隔离", (
        Step("base", interface, "测试路由器预留 DHCP 地址，核对租约。双接口板须同时就绪，使用不同 DNS。"),
        Step("trial_static", fixed, f"通过 Web 将 {title} 单独改为模板静态配置并保存，不重启，不确认。"),
        Step("saved_static", fixed, "在新的静态地址确认，检查另一个接口未被修改。"),
        Step("boot_static", fixed, "经授权手动重启，保持供电至启动完成，核对静态配置。"),
        Step("trial_dhcp", interface, f"仅将 {title} 切回 DHCP，保留静态字段，保存后暂不确认。"),
        Step("saved_dhcp", interface, "从预留的 DHCP 地址确认，核对地址、掩码、网关和 DNS。"),
        Step("boot_dhcp", interface, "经授权再次手动重启，核对 DHCP 模式和新租约。"),
    ), ("比对 DHCP ACK、两组解析器日志与实际查询出口，记录重启和重连证据。",), interface == "ethernet")


WIFI_BASE = Step("base", "wifi", "在已确认的 Wi-Fi DHCP 地址开始，AP 设为自动，有线断开。")
STATIC = Step("trial_static", "wifi_static", "只改 Wi-Fi 为模板静态配置，保存后不要确认，立即读取新地址。")
AP_LEASE = "独立客户端重新加入 AP，核实租约、子网、管理地址和页面可达性。"
PEERS = ("从隔离 HA 的记录核对在线状态和实体更新，记录每次切换的中断时长。",
         "核对 MQTT 代理重连、订阅和消息到达时间，记录消息丢失或重复。",
         "在隔离 KNX 监听端核对多播成员关系、报文和新出口，不发控制命令。",
         "核对测试 NTP 服务器的新请求与响应，记录面板重新同步的独立证据。",
         "核对两路 DHCP 租约和解析器查询日志，确认默认出口随地址就绪切换。")
WIRED_BASE = Step("base", "ethernet", "预先启用 HA、MQTT、KNX 和 SNTP。双路 DHCP 均就绪，记录有线优先基线。")
REMOVE = Step("unplug", "wifi", "拔下 RJ45，观察 Wi-Fi 回退。")
RESTORE = Step("restore", "ethernet", "恢复 DHCP 并接好 RJ45，观察重新获址、有线优先和服务恢复。")
AP_TRIAL = Step("trial_ap", "wifi", "仅将 AP 设为始终开启并保存，不确认。立即取样，剩余时间至少 165 秒。")


def timeout(browser):
    action = "立即关闭所有配置页面，保持采集程序运行。" if browser else "保留页面，不点击确认或取消。"
    return Case("浏览器断开后 AP 策略回滚" if browser else "180 秒未确认从静态地址回滚至 DHCP",
                (WIFI_BASE, AP_TRIAL if browser else STATIC,
                 Step("expired", "wifi", action + "自动计时至回滚，核对原配置和超时原因。")),
                ("核对浏览器操作录像与计时记录，期间不得有确认、取消或重启。",))


CASES = {
    "CAP": Case("固件身份和网络能力", (
        Step("identity", "wifi", "从已知的 Wi-Fi DHCP 地址比对铭牌、项目、构建标记和能力清单。"),
    ), ("核对实物板型及 Web 可见控件。Panel10 对照默认固件与外接 IP101，记录 PHY 实装状态。",)),
    "WIFI": cycle("wifi"),
    "ETH": cycle("ethernet"),
    "FAILOVER": Case("有线优先、拔线回退与插回恢复", (WIRED_BASE, REMOVE, RESTORE), PEERS, True),
    "NOLEASE": Case("有线有链路但无地址", (
        WIRED_BASE, REMOVE,
        Step("no_lease", "wifi", "仅在隔离测试路由器阻断有线 DHCP，插回 RJ45，等待有链路但无 IPv4。"),
        RESTORE,
    ), PEERS, True),
    "WIRED_ONLY": Case("无 STA 凭据的有线启动", (
        Step("wired_only", "ethernet", "使用无 STA 凭据的独立样机，插线冷启动。不得清空在用面板。"),
    ), ("比对有线租约、启动日志和首次配网页面。",), True),
    "AP": Case("常驻 AP 与 Wi-Fi 上行保护", (
        Step("base", "wifi", "从 Wi-Fi DHCP 和自动 AP 开始。在双接口板上先经授权禁用有线并确认。"),
        AP_TRIAL,
        Step("dual", "ap", "客户端加入 AP，从 AP 管理地址确认，再核对 STA 与 AP 同信道。"),
        Step("only", "ap", "保持 AP 始终开启，检查网页无法关闭最后一个上行。仅中断隔离测试路由器的 Wi-Fi 信号，再经 AP 核对。"),
        Step("rejoin", "wifi", "恢复测试路由器的 Wi-Fi 信号，等待 STA 自动重新连接，核对 AP+STA。"),
        Step("normal", "wifi", "断开 AP 客户端，恢复自动策略并确认，等待 AP 退出。"),
    ), (AP_LEASE, "记录最后一个上行开关已锁定、同信道及掉线时 AP 仍可用，确认上行设置未变。")),
    "CONFLICT": Case("AP 子网冲突及备用地址", (
        Step("dual", "ap", "有线断开。开启常驻 AP 和 STA，先接无冲突的隔离路由器。"),
        Step("conflict", "backup_ap", "将测试 STA 租约切到 192.168.4.0/24，重新加入备用 AP。"),
        Step("clear", "wifi", "恢复原路由器租约，检查 STA 和 AP 可用。完成后按原记录恢复 AP 策略。"),
    ), (AP_LEASE, "记录冲突前后路由器租约、AP 地址及恢复过程。")),
    "RECOVER": Case("自动 AP 恢复配网", (
        WIFI_BASE,
        Step("rescue", "ap", "断开隔离路由器的 Wi-Fi，等待自动 AP 出现并加入。不得清除凭据。"),
        Step("normal", "wifi", "恢复测试路由器，断开 AP 客户端，等待 STA 重连和自动 AP 退出。"),
    ), (AP_LEASE, "观察恢复配网提示。Hosted 板记录 C6 恢复，Tab5 补充冷启动和供电顺序证据。")),
    "CANCEL": Case("主动取消", (WIFI_BASE, STATIC,
        Step("cancelled", "wifi", "在倒计时内通过 Web 取消，核对原租约及已保存配置。"))),
    "TIMEOUT": timeout(False),
    "BROWSER": timeout(True),
    "POWER": Case("确认前断电恢复", (WIFI_BASE, STATIC,
        Step("power", "wifi", "剩余时间充足时经授权手动断电再上电。勿确认，等待旧 DHCP 地址复现。")),
        ("核对断电先于截止时刻的电源或独立录像记录和冷启动原因。",)),
    "INVALID": Case("非法静态掩码被拒绝", (WIFI_BASE,
        Step("rejected", "wifi", "由授权人员在隔离台架提交非连续掩码 255.0.255.0，核对 HTTP 400、invalid_netmask、wifi.ipv4.netmask。")),
        ("保存脱敏响应证据。仅有前端拦截或缺少 HTTP 400 字段错误时不得签认。",)),
}


def witnesses(board, case):
    items = list(CASES[case].witness)
    if case != "CAP":
        items.append("对照原 Dashboard、页面、Widget 绑定和 KNX 工程，核实显示及配置完整。")
    if board in RELAYS and case != "CAP":
        items.append("仅 ETH-2RO 需隔离负载，独立记录两路触点波形。禁止操作继电器。断电或重启分段评估，单独记录上电状态。")
    if board in NATIVE_WIFI and case == "WIFI":
        items.append("S3 需记录试用后内部堆最低值和网络、HTTP 任务栈余量。")
    return items
