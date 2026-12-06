# wake

手机一键唤醒家里台式机的按钮页 + ESP32 固件源码。

原理：页面往 ntfy.sh 的一个主题发一条口令消息 → 家里的 ESP32 每 10 秒轮询一次，看到口令后向局域网广播 WOL 魔术包 → 台式机从关机状态上电开机。不依赖公网 IP、不需要内网穿透、不需要备用手机常驻。

## 两个部分

| 目录 | 内容 |
| --- | --- |
| `/index.html` | 手机上的按钮页（GitHub Pages 托管） |
| `/esp32/` | ESP32 烧录用固件 `.ino` + 用 Arduino IDE 烧录的完整说明 |

## 用法

先按下面「部署」开一次 GitHub Pages，然后手机浏览器打开：

```
https://journeymoon.github.io/wake/
```

浏览器菜单 →「添加到主屏幕 / 添加到桌面」。之后点桌面图标，按那句大红按钮即可。

点击后页面会发送 `wake-dsh-7f3a`，并自动轮询 ESP32 的回执：

- `pc online` → 电脑已上线，可以远程连了 ✅
- `pc still offline` → 包已经发出，但电脑没醒 ❌（检查 BIOS 的 Wake on LAN / ErP、网口待机灯）

## 部署（只需做一次）

1. 进入本仓库 **Settings → Pages**
2. **Source** 选 `Deploy from a branch`
3. **Branch** 选 `main`，目录选 `/ (root)`
4. 点 **Save**，等 1–3 分钟
5. 访问 `https://journeymoon.github.io/wake/`

## 烧录 ESP32 固件

见 [`esp32/README.md`](esp32/README.md)。要点：Arduino IDE 2.x + ESP32 core（开发板管理器网址 `https://espressif.github.io/arduino-esp32/package_esp32_index.json`），**不需要装任何额外库**，开发板选 `ESP32 Dev Module`，改好配置区后用 115200 波特率串口验证。

> 仓库里的 `.ino` 只含占位符（`YOUR_WIFI_SSID` 等），**不会包含任何真实的 Wi-Fi 账号密码**。

## 配置

`index.html` 顶部三个常量需与 ESP32 固件一致：

| 常量 | 说明 |
| --- | --- |
| `TOPIC` | ntfy 主题名，需与固件 `TOPIC` 相同 |
| `TOKEN` | 唤醒口令，需与固件 `COMMAND_TOKEN` 相同 |
| `BASE` | ntfy 服务地址，默认 `https://ntfy.sh/` |

改完 `index.html` 提交后，GitHub Pages 通常 1 分钟内生效；浏览器有缓存时刷新页面或加 `?v=2` 之类的参数。

## 排错

| 现象 | 原因 |
| --- | --- |
| 打开是一屏 HTML 代码 | 用了 jsDelivr 地址，或 Pages 未开启 |
| 点按钮提示「发送失败」 | 手机网络不通 / `ntfy.sh` 不可达 |
| 提示「包已发出，但电脑没醒」 | ESP32 已发包，最后一跳失败：BIOS 的 Wake on LAN 关闭、ErP 开启、网口无待机供电、或换了网卡导致 MAC 变了 |
| 一直「等待超时」 | ESP32 离线：断电、Wi-Fi 密码变更、或换了路由器/网段导致固件里的 SSID/广播地址失效 |

## 安全

本仓库是公开的，页面里的主题名和口令任何人都能看到。最坏情况是别人也能摇醒这台电脑（仅此而已，无法据此登录系统）。如需收紧：把 `TOKEN` 换成更长的随机串，同时修改 ESP32 固件的 `COMMAND_TOKEN` 并重新烧录。

远程进入系统用的是向日葵，请务必在向日葵里设置固定访问密码并开启双重验证。
