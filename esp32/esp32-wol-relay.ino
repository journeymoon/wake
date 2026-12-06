/*
 * ESP32 常开唤醒中继（WOL relay）
 *
 * 作用：让一台永远在线的 ESP32 替你"守夜"，收到手机指令后把家里的台式机
 *       从关机状态（S5）唤醒。不依赖公网 IP、不需要内网穿透、不需要备用手机。
 *
 * 工作方式：
 *   1. 连家里 2.4GHz Wi-Fi，和台式机处于同一局域网；
 *   2. 每 10 秒轮询 ntfy 主题 https://ntfy.sh/<TOPIC>?poll=1&since=<游标>；
 *   3. 消息正文同时含 "wake" 和口令 → 向广播地址的 UDP 9 / 7 端口各发 3 个魔术包；
 *   4. 回执写回同一个 ntfy 主题（单页面模式）；
 *   5. 随后探测 <TARGET_IP>:445，电脑起来后补一条 "pc online after Ns"。
 *
 * 烧录：Arduino IDE → 开发板选 "ESP32 Dev Module" → 改下面"配置区" → 上传
 * 依赖：只用 ESP32 core 自带库（WiFi / WiFiUdp / HTTPClient / WiFiClientSecure），
 *       不需要额外安装任何库。
 *
 * 注意：本文件所有 Wi-Fi 账号密码、MAC、IP 均为占位符，请改成你自己的。
 */

#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

// ========================= 配置区（必须改） =========================
// 只支持 2.4GHz！ESP32 的射频不支持 5GHz 频段，SSID 千万别选 "xxx-5G"
const char *WIFI_SSID = "YOUR_WIFI_SSID";      // ← 改成你的 2.4G Wi-Fi 名称
const char *WIFI_PASS = "YOUR_WIFI_PASSWORD";  // ← 改成你的 Wi-Fi 密码

// 台式机有线网卡的 MAC（6 个字节，十六进制）。
// Windows 查法：cmd 里执行 ipconfig /all，找"物理地址"，如 10-FF-E0-C7-DA-EC
// 换网卡/换主板后必须改这里，否则魔术包目标不对，电脑不会被唤醒。
uint8_t TARGET_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

const char *TARGET_IP  = "192.168.1.100";  // ← 台式机局域网 IP（只用于探测是否已开机）
const char *BROADCAST  = "192.168.1.255";  // ← 本网段广播地址（与 IP 前三段一致）
// ====================================================================

// ntfy 主题：建议自己随机生成一串，别用示例里的
const char *TOPIC = "dsh-wake-7f3a92c4e18b0d65";
// 口令：消息里必须同时含 "wake" 和这串口令才会发包，防止别人乱发/误触
// 手机上的触发地址：https://ntfy.sh/<TOPIC>/publish?message=wake-<口令>
const char *COMMAND_TOKEN = "dsh-7f3a";
const char *BASE = "https://ntfy.sh/";

// 【单页面模式】回执发到"同一个主题"，手机上只打开一个网页就能同时看到
// 自己发的命令和 ESP32 的执行结果。想拆成两个主题，在下面末尾加回 "-ack"。
const char *ACK_URL = "https://ntfy.sh/dsh-wake-7f3a92c4e18b0d65";

const uint16_t TARGET_PORTS[] = {9, 7};  // WOL 标准端口 9，兼容端口 7
// 轮询间隔：5 秒最灵敏但发热明显；10 秒是"响应速度"和"温度"的平衡点
const unsigned long POLL_MS = 10000;

// ====================================================================

WiFiUDP udp;
String lastId = "";
unsigned long lastPoll = 0;
unsigned long lastTemp = 0;
unsigned long lastWifiTry = 0;
const unsigned long WIFI_TRY_MS = 20000;

// 检测配置是否还是占位符（避免烧完才发现忘了改）
bool configIsPlaceholder() {
  bool macZero = true;
  for (int i = 0; i < 6; i++) if (TARGET_MAC[i] != 0x00) macZero = false;
  return String(WIFI_SSID).startsWith("YOUR_") || macZero ||
         String(WIFI_PASS).startsWith("YOUR_");
}

// ---------- 小工具 ----------
String nowStamp() {
  unsigned long s = millis() / 1000;
  char buf[16];
  snprintf(buf, sizeof(buf), "%lus+", s);  // ESP32 没有 RTC，用运行时长代替时间戳
  return String(buf);
}

String httpGet(const String &url, int *code) {
  WiFiClientSecure client;
  client.setInsecure();  // 只为省 flash/省事；ntfy 是公开数据，不做证书校验
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(7000);
  if (!http.begin(client, url)) { *code = -1; return ""; }
  int rc = http.GET();
  *code = rc;
  String body;
  if (rc > 0) body = http.getString();
  http.end();
  return body;
}

void httpPost(const String &url, const String &body) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(7000);
  if (!http.begin(client, url)) return;
  http.addHeader("Content-Type", "text/plain");
  http.POST(body);
  http.end();
}

void ack(const String &text) {
  Serial.print("[ack] ");
  Serial.println(text);
  httpPost(String(ACK_URL), text);
}

// ---------- WOL ----------
void sendMagicPacket(IPAddress dest, uint16_t port) {
  uint8_t packet[102];                      // 6 字节 0xFF + 16 × 6 字节 MAC
  memset(packet, 0xFF, 6);
  for (int i = 0; i < 16; i++) {
    memcpy(packet + 6 + i * 6, TARGET_MAC, 6);
  }
  udp.beginPacket(dest, port);
  udp.write(packet, sizeof(packet));
  udp.endPacket();
}

int sendWol() {
  IPAddress bcast;
  if (!bcast.fromString(BROADCAST)) return 0;
  int sent = 0;
  for (uint16_t port : TARGET_PORTS) {
    for (int i = 0; i < 3; i++) {
      sendMagicPacket(bcast, port);
      sent++;
      delay(40);
    }
  }
  return sent;
}

// 探测台式机 445 端口（SMB）。连得上 = 系统已起来，比 ping 更可靠
bool pcOnline() {
  WiFiClient probe;
  probe.setTimeout(1200);
  bool ok = probe.connect(TARGET_IP, 445);
  probe.stop();
  return ok;
}

// ---------- ntfy ----------
// 只从 "message":"..." 字段里找 wake，避免主题名里本身带 wake 造成误判
bool extractWakeAndCursor(const String &body, bool *found, String *cursor) {
  *found = false;
  int idx = 0;
  bool any = false;
  String lastSeen = *cursor;
  while (true) {
    int mid = body.indexOf("\"message\":\"", idx);
    int iid = body.indexOf("\"id\":\"", idx);
    if (mid < 0) break;
    int mstart = mid + 11;
    int mend = body.indexOf('"', mstart);
    if (mend < 0) break;
    String msg = body.substring(mstart, mend);
    msg.toLowerCase();
    if (msg.indexOf("wake") >= 0 && msg.indexOf(COMMAND_TOKEN) >= 0) *found = true;

    // 同一条消息对象里找它前面的 id
    if (iid >= 0 && iid < mid) {
      int istart = iid + 6;
      int iend = body.indexOf('"', istart);
      if (iend > istart) { lastSeen = body.substring(istart, iend); any = true; }
    }
    idx = mend;
  }
  if (any) *cursor = lastSeen;
  return true;
}

void pollOnce() {
  // 首次运行只回看 5 秒：避免 ESP32 重启时把很久以前的旧命令当成新命令执行
  String url = String(BASE) + TOPIC + "/json?poll=1&since=" +
               (lastId.length() ? lastId : String("5s"));
  int code = 0;
  String body = httpGet(url, &code);
  if (code != 200) {
    Serial.printf("[poll] http=%d\n", code);
    return;
  }
  bool found = false;
  extractWakeAndCursor(body, &found, &lastId);
  if (!found) return;

  Serial.println("[cmd] wake received");
  int sent = sendWol();
  Serial.printf("[wol] sent %d packets\n", sent);

  unsigned long t0 = millis();
  bool up = false;
  for (int i = 0; i < 45; i++) {  // 最多等 45 秒
    if (pcOnline()) { up = true; break; }
    delay(1000);
  }
  unsigned long secs = (millis() - t0) / 1000;
  if (up) {
    ack(String("esp32 sent ") + sent + " packets, pc online after " + secs + "s (" + nowStamp() + ")");
  } else {
    ack(String("esp32 sent ") + sent + " packets, pc still offline after " + secs + "s (" + nowStamp() + ")");
  }
}

// ---------- Wi-Fi ----------
void wifiReport() {
  Serial.printf("[wifi] connected: ip=%s rssi=%d ch=%d\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI(), WiFi.channel());
}

void wifiStart() {
  Serial.print("[wifi] begin ssid=");
  Serial.print(WIFI_SSID);
  Serial.printf(" (%u bytes)\n", (unsigned)strlen(WIFI_SSID));
  WiFi.begin(WIFI_SSID, WIFI_PASS);
}

// 只负责"发起连接"。关键：调用前必须确认当前不是"正在连接"状态，
// 否则 WiFi.begin() 会被返回的 "wifi:sta is connecting, cannot set config" 打断。
void ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  if (WiFi.status() == WL_IDLE_STATUS) return;       // 正在连接中：绝对不打断
  if (millis() - lastWifiTry < WIFI_TRY_MS) return;  // 20 秒内不重复发起
  lastWifiTry = millis();
  Serial.printf("[wifi] status=%d -> retry\n", (int)WiFi.status());
  WiFi.disconnect(false, false);
  delay(300);
  wifiStart();
}

// ---------- 主流程 ----------
void setup() {
  Serial.begin(115200);
  delay(600);
  Serial.println("\n=== ESP32 WOL relay boot ===");

  if (configIsPlaceholder()) {
    Serial.println("!!! 配置区还是占位符：请修改 WIFI_SSID / WIFI_PASS / TARGET_MAC !!!");
  }
  Serial.printf("[cfg] ssid=%s  pass_len=%u\n", WIFI_SSID, (unsigned)strlen(WIFI_PASS));

  // 极简初始化顺序：mode -> setTxPower -> setSleep -> begin，只做一次。
  // 不要在 loop 里反复 mode()/begin()，也不要调用 disableLoopWDT()——
  // 那会在 core 3.x 上触发 "assert failed: xQueueSemaphoreTake" 崩溃。
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_11dBm);  // 降发射功率：离路由器不远时够用，明显更凉
  WiFi.setSleep(true);                // 开 modem sleep：空闲电流从 ~120mA 降到 ~20-40mA
  wifiStart();

  for (int i = 0; i < 30; i++) {  // 最多等 15 秒
    if (WiFi.status() == WL_CONNECTED) break;
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  udp.begin(0);
  if (WiFi.status() == WL_CONNECTED) {
    wifiReport();
    ack("esp32 boot, ip=" + WiFi.localIP().toString());
  } else {
    Serial.printf("[wifi] NOT connected (status=%d)\n", (int)WiFi.status());
    Serial.println("[check] 1) SSID 是不是 5GHz？ESP32 只支持 2.4GHz  2) 密码  3) 天线");
  }
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    ensureWifi();
    delay(1000);
    return;
  }

  // 每 60 秒报一次芯片温度（内置传感器读数偏高，看趋势即可）
  if (millis() - lastTemp > 60000) {
    lastTemp = millis();
    Serial.printf("[temp] %.1f C   rssi=%d dBm\n", temperatureRead(), WiFi.RSSI());
  }

  if (millis() - lastPoll >= POLL_MS) {
    lastPoll = millis();
    pollOnce();
  }
  delay(200);
}
