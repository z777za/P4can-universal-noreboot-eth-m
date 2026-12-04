#pragma once
#include "pin_config.h"

#if P4CAN_BOARD_ETH_M
// Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M onboard 100Mbps Ethernet (IP101GRI RMII).
// No ESP32-C6 co-processor is present: Wi-Fi and BLE remain disabled, CAN starts
// independently of link state, and Ethernet uses DHCP with automatic fallback to
// static 192.168.4.1/24 (plus mDNS http://p4can.local) for direct-cable access.
enum P4NetworkPhase : uint8_t {
  P4_NET_NOT_STARTED,
  P4_NET_PINS_FAILED,
  P4_NET_WIFI_FAILED,
  P4_NET_ADDRESS_FAILED,
  P4_NET_AP_FAILED,
  P4_NET_ETH_WAITING_LINK,
  P4_NET_ETH_DHCP_PENDING,
  P4_NET_ETH_READY_STATIC,
  P4_NET_READY
};

static bool p4NetworkPinsReady = false;
static bool p4NetworkWifiStarted = false;
static bool p4NetworkApStarted = false;
static P4NetworkPhase p4NetworkPhase = P4_NET_NOT_STARTED;
static uint32_t p4NetworkHostVersion[3] = {};
static uint32_t p4NetworkSlaveVersion[3] = {};

static volatile bool p4EthEventHooked = false;
static volatile bool p4EthStarted = false;
static volatile bool p4EthLinkUp = false;
static volatile bool p4EthHasIp = false;
static volatile bool p4EthStaticFallback = false;
static volatile bool p4EthMdnsActive = false;
static volatile bool p4EthNeedMdnsStart = false;
static volatile bool p4EthNeedMdnsStop = false;
static volatile bool p4EthNeedDhcpReset = false;
static volatile uint32_t p4EthLinkUpMs = 0;

static const char *p4NetworkPhaseName() {
  switch (p4NetworkPhase) {
    case P4_NET_PINS_FAILED: return "ETH_INIT_FAILED";
    case P4_NET_ETH_WAITING_LINK: return "ETH_WAITING_LINK";
    case P4_NET_ETH_DHCP_PENDING: return "ETH_DHCP_PENDING";
    case P4_NET_ETH_READY_STATIC: return "ETH_READY_STATIC";
    case P4_NET_READY: return "ETH_READY_DHCP";
    default: return "ETH_NOT_STARTED";
  }
}

static bool p4EthShouldFallbackToStaticPure(bool linkUp, bool hasIp, bool alreadyStatic,
                                            uint32_t linkUpMs, uint32_t nowMs,
                                            uint32_t timeoutMs = P4_ETH_DHCP_TIMEOUT_MS) {
  return linkUp && !hasIp && !alreadyStatic && (uint32_t)(nowMs - linkUpMs) >= timeoutMs;
}

static void p4EthOnEvent(arduino_event_id_t event) {
  switch (event) {
    case ARDUINO_EVENT_ETH_START:
      ETH.setHostname(P4_ETH_HOSTNAME);
      p4EthStarted = true;
      p4NetworkWifiStarted = true;
      if (!p4EthHasIp) p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
      break;
    case ARDUINO_EVENT_ETH_CONNECTED:
      p4EthLinkUp = true;
      p4EthLinkUpMs = (uint32_t)millis();
      if (!p4EthHasIp) p4NetworkPhase = P4_NET_ETH_DHCP_PENDING;
      break;
    case ARDUINO_EVENT_ETH_GOT_IP:
      p4EthHasIp = true;
      __atomic_store_n(&p4NetworkApStarted, true, __ATOMIC_RELEASE);
      p4NetworkPhase = p4EthStaticFallback ? P4_NET_ETH_READY_STATIC : P4_NET_READY;
      p4EthNeedMdnsStop = false;
      p4EthNeedMdnsStart = true;
      break;
    case ARDUINO_EVENT_ETH_LOST_IP:
      p4EthHasIp = false;
      __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
      p4EthNeedMdnsStart = false;
      p4EthNeedMdnsStop = true;
      if (p4EthLinkUp) {
        p4EthLinkUpMs = (uint32_t)millis();
        p4NetworkPhase = P4_NET_ETH_DHCP_PENDING;
      } else {
        p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
      }
      break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
      p4EthLinkUp = false;
      p4EthHasIp = false;
      __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
      p4EthNeedMdnsStart = false;
      p4EthNeedMdnsStop = true;
      if (p4EthStaticFallback) p4EthNeedDhcpReset = true;
      p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
      break;
    case ARDUINO_EVENT_ETH_STOP:
      p4EthStarted = false;
      p4EthLinkUp = false;
      p4EthHasIp = false;
      __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
      p4EthNeedMdnsStart = false;
      p4EthNeedMdnsStop = true;
      p4NetworkPhase = P4_NET_NOT_STARTED;
      break;
    default:
      break;
  }
}

static bool p4NetworkPrepare() {
  if (p4NetworkPinsReady) return true;
  if (!p4EthEventHooked) {
    Network.onEvent(p4EthOnEvent);
    p4EthEventHooked = true;
  }
  bool ok = ETH.begin(P4_ETH_PHY_TYPE, P4_ETH_PHY_ADDR, P4_ETH_PHY_MDC,
                      P4_ETH_PHY_MDIO, P4_ETH_PHY_POWER, EMAC_CLK_EXT_IN);
  if (!ok) {
    ok = ETH.begin(P4_ETH_PHY_TYPE, ESP_ETH_PHY_ADDR_AUTO, P4_ETH_PHY_MDC,
                   P4_ETH_PHY_MDIO, P4_ETH_PHY_POWER, EMAC_CLK_EXT_IN);
  }
  p4NetworkPinsReady = ok;
  p4NetworkWifiStarted = ok;
  if (!ok) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }
  if (!p4EthHasIp) p4NetworkPhase = p4EthLinkUp ? P4_NET_ETH_DHCP_PENDING : P4_NET_ETH_WAITING_LINK;
  return true;
}

static bool p4NetworkBeginWifi() {
  return p4NetworkPrepare();
}

static bool p4NetworkStartAp(const char *, const char *) {
  return p4NetworkPrepare();
}

static bool p4NetworkAllowsBle() {
  return false;
}

static String p4NetworkIpString() {
  if (!p4NetworkPinsReady || !p4EthHasIp) return String("0.0.0.0");
  return ETH.localIP().toString();
}

static bool p4NetworkReadMac(uint8_t mac[6]) {
  if (!mac) return false;
  memset(mac, 0, 6);
  if (!p4NetworkPinsReady) return false;
  ETH.macAddress(mac);
  return true;
}

static void p4NetworkLoop() {
  if (!p4NetworkPinsReady) return;

  if (p4EthNeedMdnsStop) {
    p4EthNeedMdnsStop = false;
    if (p4EthMdnsActive) {
      MDNS.end();
      p4EthMdnsActive = false;
    }
  }

  if (p4EthNeedDhcpReset) {
    p4EthNeedDhcpReset = false;
    p4EthStaticFallback = false;
    ETH.config(IPAddress((uint32_t)0), IPAddress((uint32_t)0), IPAddress((uint32_t)0));
  }

  if (p4EthShouldFallbackToStaticPure(p4EthLinkUp, p4EthHasIp, p4EthStaticFallback,
                                      p4EthLinkUpMs, (uint32_t)millis(),
                                      P4_ETH_DHCP_TIMEOUT_MS)) {
    p4EthStaticFallback = true;
    const IPAddress fallbackIp(P4_ETH_FALLBACK_IP_0, P4_ETH_FALLBACK_IP_1,
                               P4_ETH_FALLBACK_IP_2, P4_ETH_FALLBACK_IP_3);
    const IPAddress fallbackMask(255, 255, 255, 0);
    if (ETH.config(fallbackIp, fallbackIp, fallbackMask, fallbackIp)) {
      if (ETH.localIP() == fallbackIp) {
        p4EthHasIp = true;
        __atomic_store_n(&p4NetworkApStarted, true, __ATOMIC_RELEASE);
        p4NetworkPhase = P4_NET_ETH_READY_STATIC;
        p4EthNeedMdnsStart = true;
      }
      Serial.printf("[P4-CAN ETH] DHCP timeout; static fallback http://%u.%u.%u.%u (http://%s.local)\n",
                    (unsigned)P4_ETH_FALLBACK_IP_0, (unsigned)P4_ETH_FALLBACK_IP_1,
                    (unsigned)P4_ETH_FALLBACK_IP_2, (unsigned)P4_ETH_FALLBACK_IP_3,
                    P4_ETH_HOSTNAME);
    } else {
      p4EthStaticFallback = false;
    }
  }

  if (p4EthNeedMdnsStart && p4EthHasIp) {
    p4EthNeedMdnsStart = false;
    if (p4EthMdnsActive) {
      MDNS.end();
      p4EthMdnsActive = false;
    }
    if (MDNS.begin(P4_ETH_HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      p4EthMdnsActive = true;
    }
    Serial.printf("[P4-CAN ETH] %s http://%s (http://%s.local, %uMbps %s)\n",
                  p4EthStaticFallback ? "STATIC" : "DHCP",
                  ETH.localIP().toString().c_str(),
                  P4_ETH_HOSTNAME,
                  (unsigned)ETH.linkSpeed(),
                  ETH.fullDuplex() ? "FULL" : "HALF");
  }
}

#else
// The board sequence follows the supplied P4_CAN_Hosted sketch. WiFi/Hosted
// are initialized by setup(), then owned by the web task for AP changes/retries.
enum P4NetworkPhase : uint8_t {
  P4_NET_NOT_STARTED, P4_NET_PINS_FAILED, P4_NET_WIFI_FAILED,
  P4_NET_ADDRESS_FAILED, P4_NET_AP_FAILED, P4_NET_READY
};
static bool p4NetworkPinsReady = false;
static bool p4NetworkWifiStarted = false;
static bool p4NetworkApStarted = false;
static P4NetworkPhase p4NetworkPhase = P4_NET_NOT_STARTED;
static uint32_t p4NetworkHostVersion[3] = {};
static uint32_t p4NetworkSlaveVersion[3] = {};

// 由 p4_uplink.h 实现：上游中继开着时 Wi-Fi 必须以 AP+STA 起，
// 否则下面的 WiFi.mode(WIFI_AP) 会把 STA 顶掉，中继永远连不上。
static bool p4UplinkWanted();

static const char *p4NetworkPhaseName() {
  switch (p4NetworkPhase) {
    case P4_NET_PINS_FAILED: return "HOSTED_PINS_FAILED";
    case P4_NET_WIFI_FAILED: return "HOSTED_WIFI_FAILED";
    case P4_NET_ADDRESS_FAILED: return "AP_ADDRESS_FAILED";
    case P4_NET_AP_FAILED: return "AP_START_FAILED";
    case P4_NET_READY: return "READY";
    default: return "NOT_STARTED";
  }
}

static bool p4NetworkPrepare() {
  // Connected to C6 IO2: leave the external pull-up in control, as in the
  // reference sketch. The Hosted driver owns C6 EN/reset on GPIO54.
  pinMode(HOSTED_C6_BOOT, INPUT);
  p4NetworkPinsReady = hostedSetPins(HOSTED_CLK, HOSTED_CMD, HOSTED_D0,
      HOSTED_D1, HOSTED_D2, HOSTED_D3, HOSTED_RESET);
  if (!p4NetworkPinsReady) p4NetworkPhase = P4_NET_PINS_FAILED;
  return p4NetworkPinsReady;
}

static bool p4NetworkBeginWifi() {
  if (!p4NetworkPinsReady) { p4NetworkPhase = P4_NET_PINS_FAILED; return false; }
  if (p4NetworkWifiStarted) return true;
  // Do not disconnect(true)/switch WiFi off: that tears down ESP-Hosted.
  const wifi_mode_t wantMode = p4UplinkWanted() ? WIFI_AP_STA : WIFI_AP;
  if (!WiFi.mode(wantMode)) { p4NetworkPhase = P4_NET_WIFI_FAILED; return false; }
  p4NetworkWifiStarted = true;
  hostedGetHostVersion(&p4NetworkHostVersion[0], &p4NetworkHostVersion[1], &p4NetworkHostVersion[2]);
  hostedGetSlaveVersion(&p4NetworkSlaveVersion[0], &p4NetworkSlaveVersion[1], &p4NetworkSlaveVersion[2]);
  return true;
}

static bool p4NetworkStartAp(const char *ssid, const char *password) {
  if (!p4NetworkBeginWifi()) return false;
  if (!WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0))) {
    p4NetworkPhase = P4_NET_ADDRESS_FAILED;
    return false;
  }
  if (!WiFi.softAP(ssid, password)) { p4NetworkPhase = P4_NET_AP_FAILED; return false; }
  p4NetworkPhase = P4_NET_READY;
  // This admission gate only opens after the first successful AP start. Runtime
  // SSID changes reuse the active Hosted transport, including an active BLE host.
  __atomic_store_n(&p4NetworkApStarted, true, __ATOMIC_RELEASE);
  return true;
}

static bool p4NetworkAllowsBle() {
  return __atomic_load_n(&p4NetworkApStarted, __ATOMIC_ACQUIRE);
}

static void p4NetworkLoop() {}
#endif
