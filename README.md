# wake

手机一键唤醒家里台式机的按钮页。原理：页面发一条消息到 ntfy.sh 主题 → 家里的 ESP32 轮询到口令后发 WOL 魔术包 → 台式机开机。

## 用法

用手机浏览器打开以下任一地址，然后「添加到主屏幕」：

- `https://cdn.jsdelivr.net/gh/journeymoon/wake@main/index.html`
- `https://journeymoon.github.io/wake/`（需在仓库 Settings → Pages 开启）

点击红色按钮：页面会发送 `wake-dsh-7f3a`，并自动等待 ESP32 的回执（`pc online` / `pc still offline`）。

## 配置

`index.html` 顶部三个常量需与 ESP32 固件一致：

| 常量 | 说明 |
| --- | --- |
| `TOPIC` | ntfy 主题名，需与固件 `TOPIC` 相同 |
| `TOKEN` | 唤醒口令，需与固件 `COMMAND_TOKEN` 相同 |
| `BASE` | ntfy 服务地址，默认 `https://ntfy.sh/` |

## 注意

本仓库是公开的，页面里的主题和口令任何人都能看到。最坏情况是别人也能摇醒这台电脑（无法据此登录系统）。如需收紧，请修改口令并同步更新 ESP32 固件。
