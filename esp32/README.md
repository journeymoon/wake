# ESP32 固件烧录说明

这个目录是“手机一键开机”的最后一跳：ESP32 插在家里，轮询 ntfy 主题，看到口令就发 WOL 魔术包把台式机叫醒。

## 1. 需要什么

### 硬件

| 东西 | 说明 |
| --- | --- |
| ESP32 开发板 | 推荐 `ESP32-WROOM-32`（或无外置天线需求的型号）。¥15–25 |
| 5V 供电 | USB 充电头 + 能传数据的 USB 线（**只能充电的线烧不了固件**） |
| Wi-Fi | **2.4GHz**。ESP32 不支持 5GHz，SSID 带 `-5G` 的连不上 |

> 如果买的是 `ESP32-WROOM-32UE`（外置天线版），板上有个 2mm 左右的 **IPEX/U.FL（MHF1）** 天线座，**必须把配套天线扣上去**，否则信号极差、频繁掉线。

### 软件

| 东西 | 说明 |
| --- | --- |
| Arduino IDE 2.x | `https://www.arduino.cc/en/software` |
| ESP32 开发板核心 | 开发板管理器里搜 `esp32` 装 `esp32 by Espressif Systems`（2.x 或 3.x 都行） |
| **额外的库** | **不需要**。固件只用 ESP32 自带的 `WiFi.h` / `WiFiClient.h` / `HTTPClient.h` |

首次安装 ESP32 核心要先加开发板管理器网址：

```
https://espressif.github.io/arduino-esp32/package_esp32_index.json
```

路径：`文件 → 首选项 → 附加开发板管理器网址`。加完去 `工具 → 开发板 → 开发板管理器` 搜 `esp32` 安装（约 500MB，等它下完）。

## 2. 改配置（就改文件顶部这几行）

| 常量 | 填什么 |
| --- | --- |
| `WIFI_SSID` | 家里的 **2.4GHz** Wi-Fi 名 |
| `WIFI_PASS` | 该 Wi-Fi 密码 |
| `TARGET_MAC` | 台式机有线网卡的 MAC，形如 `{0x10,0xFF,0xE0,0xC7,0xDA,0xEC}` |
| `TARGET_IP` | 台式机的内网 IP（仅用于“判断开机没有”） |
| `BROADCAST` | 家里网段的广播地址，`192.168.1.x` 网段就是 `192.168.1.255` |
| `TOPIC` | ntfy 主题名，要和 `index.html` 里的 `TOPIC` 一模一样 |
| `COMMAND_TOKEN` | 唤醒口令，要和 `index.html` 里的 `TOKEN` 一样 |

**网络要求：ESP32 只要连到和电脑同一个局域网就行**——同一个路由器、同一网段，ESP32 连 Wi-Fi、电脑插网线也算；不需要公网 IP、不需要端口映射。路由器若开了「无线客户端隔离 / AP 隔离」，广播包会被丢掉，务必关掉。

怎么查台式机的 MAC 和内网 IP（Windows）：`Win+R` → `cmd` → `ipconfig /all`，找有线网卡那一段的「物理地址」和「IPv4 地址」。

## 3. 烧录

1. `工具 → 开发板` 选 **ESP32 Dev Module**
2. `工具 → 端口` 选新出现的 `COMx`
3. 点上传（→ 图标）。若一直卡在 `Connecting...`，**按住板子上的 BOOT 键**再点上传，出现 `Writing...` 后松手
4. 上传完 `工具 → 串口监视器`，波特率 **115200**

## 4. 正常长什么样

```
[cfg] ssid=YOUR_WIFI_SSID pass_len=8
[wifi] begin
....
[wifi] connected: ip=192.168.x.x rssi=-65 ch=1
[ack] esp32 boot, ip=192.168.x.x
```

之后每 10 秒轮询一次 ntfy。在留言板发一条口令后，串口会打印：

```
[cmd] wake token ok, sending magic packets
[sent] 12 packets
[ack] esp32 sent 12 packets, pc online after 23s
```

（`12` = 2 个广播地址 × 2 个端口 × 3 次重复，正常。）

冷却提示：固件每 60 秒会打印一行 `[temp] … C rssi=…`，`50–65℃` 属正常。如果烫到无法持续触摸、或闻到焦味，立刻断电检查接线。

## 5. 常见故障

| 现象 | 原因 / 处理 |
| --- | --- |
| `[cfg] ssid=` 后面的名字带 `-5G` | 连到 5GHz 网络了，ESP32 不支持，改填 2.4G 的 SSID |
| `[wifi] failed, retry later` 一直循环 | 密码错、SSID 错、或路由器开了 MAC 过滤 |
| 连上了但发不出包 | `BROADCAST` 填错网段，或路由器开了 AP 隔离 |
| 包发了，电脑没醒 | BIOS 的 `Wake on LAN` 关着 / `ErP` 开着 / 关机时拔了插排 / 换了网卡导致 `TARGET_MAC` 不对 |
| 上传时 `Connecting...` 卡死 | 按住 BOOT 键再上传 |
| 偶发重启、乱码 | 供电不足。换 5V/1A 以上充电头，别用电脑 USB 口 |

## 6. 安全

- 仓库里的固件只含占位符，**不要把自己的 Wi-Fi 密码提交到公开仓库**；
- ntfy.sh 是公共实例、没有认证，所以真正保护的是 `COMMAND_TOKEN`（口令）。口令泄了最多是别人能摇醒你的电脑（无法登录）；
- 想更稳：把口令换成随机长串，`index.html` 和固件两处同步改，重新烧录。
