# ESP32 WOL 中继固件

用一块 ESP32 代替"备用手机"做 7×24 的唤醒中继：手机上点一下 → ntfy.sh 收到口令 → ESP32 轮询到 → 向局域网发 WOL 魔术包 → 台式机从关机状态开机。

主程序：[`esp32-wol-relay.ino`](esp32-wol-relay.ino)

## 一、需要准备什么

### 硬件

| 东西 | 说明 | 参考价 |
| --- | --- | --- |
| ESP32 开发板 | ESP32-WROOM-32 或 32UE（DEVKIT V1 / NodeMCU-32S 均可） | ¥15–25 |
| USB 数据线 | **必须能传数据**，很多线只能充电 | — |
| 5V 电源 | USB 充电头或电脑 USB 口，长期插电常开 | — |
| 天线 | 若是 32UE（外置天线版），**必须把 IPEX/U.FL 天线扣上**，否则信号极差 | — |

### 软件（Arduino IDE）

1. **Arduino IDE 2.x**（[官网下载](https://www.arduino.cc/en/software)）
2. **ESP32 开发板支持包**：只需装这一个，其余库全部自带。
   - `文件 → 首选项 → 附加开发板管理器网址` 填入：
     ```
     https://espressif.github.io/arduino-esp32/package_esp32_index.json
     ```
   - `工具 → 开发板 → 开发板管理器`，搜索 **esp32**，安装 **esp32 by Espressif Systems**（3.x 已验证可用，体积约 300MB，要等几分钟）
3. **USB 串口驱动**（不少板子需要）：看板子上的串口芯片，装 **CP210x**（Silicon Labs）或 **CH340**（沁恒）驱动；设备管理器里出现 `COMx` 就说明正常。

> ❗ **不需要装任何额外库**。`WiFi.h`、`WiFiUdp.h`、`HTTPClient.h`、`WiFiClientSecure.h` 都在 ESP32 core 里，Arduino IDE 里不用再去「库管理器」装东西。

## 二、烧录步骤

1. 用 Arduino IDE 打开 `esp32-wol-relay.ino`；
2. **改「配置区」**（文件开头，必须改，否则唤醒不到你的电脑）：

   | 常量 | 改成什么 | 怎么查 |
   | --- | --- | --- |
   | `WIFI_SSID` | 家里 **2.4GHz** Wi-Fi 名称 | 手机 Wi-Fi 列表；带 `-5G` 的不能用 |
   | `WIFI_PASS` | Wi-Fi 密码 | — |
   | `TARGET_MAC[6]` | 台式机**有线网卡** MAC | Windows `cmd` 执行 `ipconfig /all`，看「物理地址」，如 `10-FF-E0-C7-DA-EC` → `{0x10,0xFF,0xE0,0xC7,0xDA,0xEC}` |
   | `TARGET_IP` | 台式机局域网 IP | `ipconfig` 里的「IPv4 地址」；建议在路由器里给它做**静态绑定/DHCP 保留** |
   | `BROADCAST` | 本网段广播地址 | IP 前三段 + `.255`，如 `192.168.1.255` |

3. `工具 → 开发板` 选 **ESP32 Dev Module**；`工具 → 端口` 选出现的 `COMx`；
4. 点 **上传**（→ 按钮）。若卡在 `Connecting...`，**按住板上 BOOT 键**再点上传，看到 `Writing at 0x...` 后松手；
5. 上传完成后打开 **串口监视器**，波特率 **115200**。

### 正常启动应该看到

```
=== ESP32 WOL relay boot ===
[cfg] ssid=你的WiFi  pass_len=8
....
[wifi] connected: ip=192.168.1.136 rssi=-65 ch=1
[ack] esp32 boot, ip=192.168.1.136
[temp] 48.3 C   rssi=-65 dBm     ← 每 60 秒一条
```

然后在 `https://ntfy.sh/<TOPIC>` 里也能看到 `esp32 boot, ip=...` 这条回执。

## 三、验证

1. **先别关机**，在浏览器打开 `https://ntfy.sh/<TOPIC>/publish?message=wake-<口令>`，串口应打印：
   ```
   [cmd] wake received
   [wol] sent 12 packets
   [ack] esp32 sent 12 packets, pc online after 3s (37s+)
   ```
2. 再**正常关机**，同样发一次，1 分钟内应看到 `pc online after Ns`，电脑风扇转起来。

## 四、常见问题

| 现象 | 原因 / 处理 |
| --- | --- |
| 串口一直 `[wifi] failed` 或 `status=6` | ① SSID 是 5GHz（ESP32 只支持 2.4GHz）② 密码错 ③ 路由器开了「无线客户端隔离/AP 隔离」 |
| `assert failed: xQueueSemaphoreTake queue.c:1709` 反复重启 | 旧写法（`disableLoopWDT()` + 在 loop 里反复 `WiFi.begin()`）在 core 3.x 触发断言。本文件已修好；若你把 core 降到 2.0.17 也正常 |
| `wifi:sta is connecting, cannot set config` | 上一轮连接还没结束就再次 `WiFi.begin()`。本文件用 20 秒闸门 + `WL_IDLE_STATUS` 保护，不要改成每轮都调 |
| 上传报 `Failed to connect to ESP32` | 按住 BOOT 键再上传；换一根**能传数据**的线；换 USB 口 |
| 设备管理器里没有 COM 口 | 缺 CP210x / CH340 驱动 |
| 能发魔术包但电脑不醒 | **最后一跳**问题：BIOS 里 `Wake on LAN = Enabled`、`ErP = Disabled`；关机后网口灯要亮；MAC/IP 是否改对；换了网卡/主板要重改 |
| 芯片发烫 | 属正常（Wi-Fi 峰值电流 200mA+，LDO 发热）。本文件已把轮询降到 10 秒、发射功率降到 11dBm、开启 modem sleep。手能一直按住就不算过热 |

## 五、安全提示

- 固件里的 `TOPIC` 和 `COMMAND_TOKEN` 是**唯一凭据**：知道这两样的人可以摇醒你的电脑（但无法据此登录系统）。建议换成自己随机生成的串，并在手机按钮页里同步修改。
- 本仓库公开，若你把真实口令写进来了，等于公开。
- 换成更长的 `COMMAND_TOKEN` 后，手机端 `index.html` 的 `TOKEN` 也要一起改。
