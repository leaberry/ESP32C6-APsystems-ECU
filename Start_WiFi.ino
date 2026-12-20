// ************************************************************************************
// *                        START Wi-Fi
// ************************************************************************************
volatile uint8_t lastWifiDisconnectReason = 0;
namespace {
portMUX_TYPE wifiDisconnectMux = portMUX_INITIALIZER_UNLOCKED;
volatile uint32_t wifiDisconnectCount = 0;
volatile int64_t lastWifiDisconnectAtUs = 0;
}

static void wifiDisconnectSnapshot(uint8_t &reason, uint32_t &count,
                                   int64_t &atUs) {
  portENTER_CRITICAL(&wifiDisconnectMux);
  reason = lastWifiDisconnectReason;
  count = wifiDisconnectCount;
  atUs = lastWifiDisconnectAtUs;
  portEXIT_CRITICAL(&wifiDisconnectMux);
}

String wifiLastDisconnectReasonText() {
  uint8_t reason; uint32_t count; int64_t atUs;
  wifiDisconnectSnapshot(reason, count, atUs);
  if (!count) return F("None");
  const char *name = WiFi.STA.disconnectReasonName((wifi_err_reason_t)reason);
  return String(name && name[0] ? name : "unknown") + F(" (code ") +
      String(reason) + ')';
}

uint32_t wifiDisconnectsSinceBoot() {
  uint8_t reason; uint32_t count; int64_t atUs;
  wifiDisconnectSnapshot(reason, count, atUs);
  return count;
}

String wifiLastDisconnectTimestamp() {
  uint8_t reason; uint32_t count; int64_t atUs;
  wifiDisconnectSnapshot(reason, count, atUs);
  if (!count || !atUs) return F("Never since boot");
  int64_t ageUs = esp_timer_get_time() - atUs;
  if (ageUs < 0) ageUs = 0;
  uint64_t ageSeconds = (uint64_t)ageUs / 1000000ULL;
  if (!timeRetrieved || ecuYear(ecuNow()) < 2020) {
    String text = F("Uptime ");
    text += String((unsigned long)(atUs / 1000000LL));
    text += F(" seconds");
    return text;
  }
  time_t occurred = ecuNow() - (time_t)ageSeconds;
  char text[24];
  snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d",
           ecuYear(occurred), ecuMonth(occurred), ecuDay(occurred),
           ecuHour(occurred), ecuMinute(occurred), ecuSecond(occurred));
  return String(text);
}

String wifiActiveHostname() {
  const char *active = WiFi.STA.getHostname();
  return active && active[0] ? String(active) : String("Unavailable");
}

bool wifiStartStationWithHostname(const String &hostname) {
  // Arduino 3.3.8 copies the global hostname into the netif when STA starts.
  // Setting it after mode() only changes the global default, not DHCP's name.
  if (!WiFi.setHostname(hostname.c_str()) || !WiFi.mode(WIFI_STA)) return false;
  return wifiActiveHostname() == hostname;
}

void start_wifi() {
  String storedSsid;
  String storedPassword;
  String hostname;
  bool useDhcp = true;
  String staticIpText;
  String netmaskText;
  String gatewayText;
  loadStoredWifiCredentials(storedSsid, storedPassword, hostname);
  loadStoredWifiAddressing(useDhcp, staticIpText, netmaskText, gatewayText);

  if (storedSsid.isEmpty()) {
    Serial.println(F("No saved Wi-Fi configuration"));
    start_portal();
    return;
  }

  Serial.println("Connecting to " + storedSsid + " as " + hostname);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(false);
  if (!wifiStartStationWithHostname(hostname)) {
    Serial.println(F("Could not apply station hostname; opening setup portal"));
    start_portal();
    return;
  }
  if (!useDhcp) {
    IPAddress staticIp;
    IPAddress netmask;
    IPAddress gateway;
    if (!staticIp.fromString(staticIpText) ||
        !netmask.fromString(netmaskText) ||
        !gateway.fromString(gatewayText) ||
        !WiFi.config(staticIp, gateway, netmask, gateway)) {
      Serial.println(F("Invalid stored static IP configuration; opening setup portal"));
      start_portal();
      return;
    }
    Serial.println("Static IP: " + staticIp.toString());
  }
  WiFi.onEvent(
      [](WiFiEvent_t, WiFiEventInfo_t info) {
        portENTER_CRITICAL(&wifiDisconnectMux);
        lastWifiDisconnectReason = info.wifi_sta_disconnected.reason;
        ++wifiDisconnectCount;
        lastWifiDisconnectAtUs = esp_timer_get_time();
        portEXIT_CRITICAL(&wifiDisconnectMux);
        flightRecorderWifiEvent();
      },
      WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

  constexpr uint8_t connectAttempts = 2;
  constexpr uint32_t connectTimeoutMs = 20000UL;
  for (uint8_t attempt = 0;
       attempt < connectAttempts && WiFi.status() != WL_CONNECTED;
       ++attempt) {
    Serial.println("Wi-Fi connection attempt " + String(attempt + 1) +
                   "/" + String(connectAttempts));
    WiFi.begin(storedSsid.c_str(), storedPassword.c_str());
    const uint32_t startedAt = millis();
    while (WiFi.status() != WL_CONNECTED &&
           (uint32_t)(millis() - startedAt) < connectTimeoutMs) {
      delay(250);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED && attempt + 1 < connectAttempts) {
      Serial.println("Wi-Fi attempt failed, reason " +
                     String(lastWifiDisconnectReason) + " (" +
                     WiFi.STA.disconnectReasonName(
                         (wifi_err_reason_t)lastWifiDisconnectReason) +
                     "); retrying");
      WiFi.disconnect(false, false);
      delay(750);
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Wi-Fi connection failed, reason " +
                   String(lastWifiDisconnectReason) + " (" +
                   WiFi.STA.disconnectReasonName(
                       (wifi_err_reason_t)lastWifiDisconnectReason) +
                   ")");
    start_portal();
    return;
  }

  WiFi.setAutoReconnect(true);
  flightRecorderManageStation(true);
  Serial.println();
  Serial.println("Wi-Fi connected: " + WiFi.localIP().toString());
  Serial.println("Configured hostname: " + hostname);
  Serial.println("Active station hostname: " + wifiActiveHostname());
  Serial.println(useDhcp ? F("Hostname advertised through DHCP") :
                           F("Static IP: no DHCP hostname advertisement"));
  start_server();
}

bool loginBoth(AsyncWebServerRequest *request, String who) {
  if (request->authenticate("admin", pswd)) return true;
  if (request->authenticate("user", userPwd)) {
    if (who == "both") return true;
    request->send(403, "text/html; charset=utf-8",
        "<!doctype html><meta name=viewport content=\"width=device-width,initial-scale=1\">"
        "<title>Administrator access required</title><h1>Administrator access required</h1>"
        "<p>You are signed in as a read-only user. To make changes, open the ECU in a private browser window and sign in as admin.</p>"
        "<p><a href=\"/\">Return to dashboard</a></p>");
    return false;
  }
  request->requestAuthentication();
  return false;
}
