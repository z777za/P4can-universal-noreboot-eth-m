#pragma once
#include "pin_config.h"

#if P4CAN_BOARD_ETH_M
// Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M custom Ethernet stack (IP101GRI RMII):
//   - Static IP 192.168.4.1/24
//   - Built-in DHCP server (ESP_NETIF_DHCP_SERVER), pool 192.168.4.10 - 192.168.4.99
//   - mDNS responder http://p4can.local
//   - No ESP32-C6 co-processor: Wi-Fi and BLE remain disabled, CAN starts independently.
enum P4NetworkPhase : uint8_t {
  P4_NET_NOT_STARTED,
  P4_NET_PINS_FAILED,
  P4_NET_WIFI_FAILED,
  P4_NET_ADDRESS_FAILED,
  P4_NET_AP_FAILED,
  P4_NET_ETH_WAITING_LINK,
  P4_NET_READY
};

static bool p4NetworkPinsReady = false;
static bool p4NetworkWifiStarted = false;
static bool p4NetworkApStarted = false;
static P4NetworkPhase p4NetworkPhase = P4_NET_NOT_STARTED;
static uint32_t p4NetworkHostVersion[3] = {};
static uint32_t p4NetworkSlaveVersion[3] = {};

static esp_netif_t *p4EthNetif = nullptr;
static esp_eth_handle_t p4EthHandle = nullptr;
static void *p4EthGlue = nullptr;
static uint8_t p4EthMac[6] = {};

static volatile bool p4EthEventHooked = false;
static volatile bool p4EthStarted = false;
static volatile bool p4EthLinkUp = false;
static volatile bool p4EthHasIp = false;
static volatile bool p4EthDhcpServerActive = false;
static volatile uint32_t p4EthSpeedMbps = 0;
static volatile bool p4EthFullDuplex = false;
static volatile bool p4EthMdnsActive = false;
static volatile bool p4EthNeedMdnsStart = false;
static volatile bool p4EthNeedMdnsStop = false;

static const char *p4NetworkPhaseName() {
  switch (p4NetworkPhase) {
    case P4_NET_PINS_FAILED: return "ETH_INIT_FAILED";
    case P4_NET_ETH_WAITING_LINK: return "ETH_DHCPS_WAIT_LINK";
    case P4_NET_READY: return "ETH_DHCPS_READY";
    default: return "ETH_NOT_STARTED";
  }
}

static bool p4EthConfigureStaticAndDhcpServer(esp_netif_t *netif) {
  if (!netif) return false;
  esp_netif_dhcps_stop(netif);

  esp_netif_ip_info_t ipInfo = {};
  IP4_ADDR(&ipInfo.ip, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_IP_3);
  IP4_ADDR(&ipInfo.gw, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_IP_3);
  IP4_ADDR(&ipInfo.netmask, 255, 255, 255, 0);
  if (esp_netif_set_ip_info(netif, &ipInfo) != ESP_OK) return false;

  dhcps_lease_t lease = {};
  lease.enable = true;
  IP4_ADDR(&lease.start_ip, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_DHCP_POOL_START);
  IP4_ADDR(&lease.end_ip, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_DHCP_POOL_END);
  if (esp_netif_dhcps_option(netif, ESP_NETIF_OP_SET, ESP_NETIF_REQUESTED_IP_ADDRESS,
                             &lease, sizeof(lease)) != ESP_OK) {
    return false;
  }

  const esp_err_t startErr = esp_netif_dhcps_start(netif);
  const bool ok = (startErr == ESP_OK || startErr == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED);
  p4EthDhcpServerActive = ok;
  p4EthHasIp = ok;
  return ok;
}

static void p4EthEventHandler(void *, esp_event_base_t eventBase, int32_t eventId, void *) {
  if (eventBase != ETH_EVENT) return;
  switch (eventId) {
    case ETHERNET_EVENT_START: {
      if (p4EthHandle) esp_eth_ioctl(p4EthHandle, ETH_CMD_G_MAC_ADDR, p4EthMac);
      if (p4EthNetif) {
        esp_netif_set_hostname(p4EthNetif, P4_ETH_HOSTNAME);
        p4EthConfigureStaticAndDhcpServer(p4EthNetif);
      }
      p4EthStarted = true;
      p4NetworkWifiStarted = true;
      if (!p4EthLinkUp) p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
      break;
    }
    case ETHERNET_EVENT_CONNECTED: {
      p4EthLinkUp = true;
      if (p4EthHandle) {
        eth_speed_t spd = ETH_SPEED_10M;
        eth_duplex_t dup = ETH_DUPLEX_HALF;
        if (esp_eth_ioctl(p4EthHandle, ETH_CMD_G_SPEED, &spd) == ESP_OK) {
          p4EthSpeedMbps = (spd == ETH_SPEED_100M) ? 100u : 10u;
        }
        if (esp_eth_ioctl(p4EthHandle, ETH_CMD_G_DUPLEX_MODE, &dup) == ESP_OK) {
          p4EthFullDuplex = (dup == ETH_DUPLEX_FULL);
        }
      }
      if (p4EthNetif && !p4EthDhcpServerActive) {
        p4EthConfigureStaticAndDhcpServer(p4EthNetif);
      }
      p4EthHasIp = true;
      __atomic_store_n(&p4NetworkApStarted, true, __ATOMIC_RELEASE);
      p4NetworkPhase = P4_NET_READY;
      p4EthNeedMdnsStop = false;
      p4EthNeedMdnsStart = true;
      break;
    }
    case ETHERNET_EVENT_DISCONNECTED: {
      p4EthLinkUp = false;
      p4EthSpeedMbps = 0;
      p4EthFullDuplex = false;
      __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
      p4EthNeedMdnsStart = false;
      p4EthNeedMdnsStop = true;
      p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
      break;
    }
    case ETHERNET_EVENT_STOP: {
      p4EthStarted = false;
      p4EthLinkUp = false;
      p4EthHasIp = false;
      p4EthDhcpServerActive = false;
      p4EthSpeedMbps = 0;
      p4EthFullDuplex = false;
      __atomic_store_n(&p4NetworkApStarted, false, __ATOMIC_RELEASE);
      p4EthNeedMdnsStart = false;
      p4EthNeedMdnsStop = true;
      p4NetworkPhase = P4_NET_NOT_STARTED;
      break;
    }
    default:
      break;
  }
}

static bool p4NetworkPrepare() {
  if (p4NetworkPinsReady) return true;

  const esp_err_t netifErr = esp_netif_init();
  if (netifErr != ESP_OK && netifErr != ESP_ERR_INVALID_STATE) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }
  const esp_err_t loopErr = esp_event_loop_create_default();
  if (loopErr != ESP_OK && loopErr != ESP_ERR_INVALID_STATE) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }

  if (!p4EthEventHooked) {
    if (esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, &p4EthEventHandler, nullptr) != ESP_OK) {
      p4NetworkPhase = P4_NET_PINS_FAILED;
      return false;
    }
    p4EthEventHooked = true;
  }

  if (!p4EthNetif) {
    esp_netif_inherent_config_t ethBaseCfg = ESP_NETIF_INHERENT_DEFAULT_ETH();
    ethBaseCfg.flags = (esp_netif_flags_t)(
        (ethBaseCfg.flags & ~ESP_NETIF_DHCP_CLIENT) |
        ESP_NETIF_DHCP_SERVER |
        ESP_NETIF_FLAG_AUTOUP);
    ethBaseCfg.if_key = "ETH_DHCPS";
    ethBaseCfg.if_desc = "eth_dhcps";
    ethBaseCfg.get_ip_event = 0;
    ethBaseCfg.lost_ip_event = 0;

    esp_netif_ip_info_t ipInfo = {};
    IP4_ADDR(&ipInfo.ip, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_IP_3);
    IP4_ADDR(&ipInfo.gw, P4_ETH_IP_0, P4_ETH_IP_1, P4_ETH_IP_2, P4_ETH_IP_3);
    IP4_ADDR(&ipInfo.netmask, 255, 255, 255, 0);
    ethBaseCfg.ip_info = &ipInfo;

    esp_netif_config_t netifCfg = {
        .base = &ethBaseCfg,
        .driver = nullptr,
        .stack = ESP_NETIF_NETSTACK_DEFAULT_ETH,
    };
    p4EthNetif = esp_netif_new(&netifCfg);
    if (!p4EthNetif) {
      p4NetworkPhase = P4_NET_PINS_FAILED;
      return false;
    }
    p4EthConfigureStaticAndDhcpServer(p4EthNetif);
  }

  eth_mac_config_t macConfig = ETH_MAC_DEFAULT_CONFIG();
  eth_esp32_emac_config_t emacConfig = ETH_ESP32_EMAC_DEFAULT_CONFIG();
  emacConfig.smi_gpio.mdc_num = P4_ETH_PHY_MDC;
  emacConfig.smi_gpio.mdio_num = P4_ETH_PHY_MDIO;
  emacConfig.clock_config.rmii.clock_mode = EMAC_CLK_EXT_IN;
  emacConfig.clock_config.rmii.clock_gpio = (emac_rmii_clock_gpio_t)P4_ETH_RMII_REF_CLK;
  emacConfig.emac_dataif_gpio.rmii.tx_en_num = P4_ETH_RMII_TX_EN;
  emacConfig.emac_dataif_gpio.rmii.txd0_num = P4_ETH_RMII_TXD0;
  emacConfig.emac_dataif_gpio.rmii.txd1_num = P4_ETH_RMII_TXD1;
  emacConfig.emac_dataif_gpio.rmii.crs_dv_num = P4_ETH_RMII_CRS_DV;
  emacConfig.emac_dataif_gpio.rmii.rxd0_num = P4_ETH_RMII_RXD0;
  emacConfig.emac_dataif_gpio.rmii.rxd1_num = P4_ETH_RMII_RXD1;

  esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emacConfig, &macConfig);
  if (!mac) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }

  eth_phy_config_t phyConfig = ETH_PHY_DEFAULT_CONFIG();
  phyConfig.phy_addr = P4_ETH_PHY_ADDR;
  phyConfig.reset_gpio_num = P4_ETH_PHY_POWER;
  esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phyConfig);
  esp_eth_config_t ethConfig = ETH_DEFAULT_CONFIG(mac, phy);

  if (!phy || esp_eth_driver_install(&ethConfig, &p4EthHandle) != ESP_OK) {
    if (phy) phy->del(phy);
    phyConfig.phy_addr = ESP_ETH_PHY_ADDR_AUTO;
    phy = esp_eth_phy_new_ip101(&phyConfig);
    ethConfig = ETH_DEFAULT_CONFIG(mac, phy);
    if (!phy || esp_eth_driver_install(&ethConfig, &p4EthHandle) != ESP_OK) {
      if (phy) phy->del(phy);
      mac->del(mac);
      p4NetworkPhase = P4_NET_PINS_FAILED;
      return false;
    }
  }

  p4EthGlue = esp_eth_new_netif_glue(p4EthHandle);
  if (!p4EthGlue || esp_netif_attach(p4EthNetif, p4EthGlue) != ESP_OK) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }
  if (esp_eth_start(p4EthHandle) != ESP_OK) {
    p4NetworkPhase = P4_NET_PINS_FAILED;
    return false;
  }

  p4NetworkPinsReady = true;
  p4NetworkWifiStarted = true;
  if (!p4EthLinkUp) p4NetworkPhase = P4_NET_ETH_WAITING_LINK;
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
  char buf[20];
  snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
           (unsigned)P4_ETH_IP_0, (unsigned)P4_ETH_IP_1,
           (unsigned)P4_ETH_IP_2, (unsigned)P4_ETH_IP_3);
  return String(buf);
}

static bool p4NetworkReadMac(uint8_t mac[6]) {
  if (!mac) return false;
  memcpy(mac, p4EthMac, 6);
  return p4NetworkPinsReady;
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

  if (p4EthNeedMdnsStart && p4EthLinkUp) {
    p4EthNeedMdnsStart = false;
    if (p4EthMdnsActive) {
      MDNS.end();
      p4EthMdnsActive = false;
    }
    if (MDNS.begin(P4_ETH_HOSTNAME)) {
      MDNS.addService("http", "tcp", 80);
      p4EthMdnsActive = true;
    }
    Serial.printf("[P4-CAN ETH] Static http://%u.%u.%u.%u (http://%s.local, DHCP Server %u.%u.%u.%u-%u, %luMbps %s)\n",
                  (unsigned)P4_ETH_IP_0, (unsigned)P4_ETH_IP_1,
                  (unsigned)P4_ETH_IP_2, (unsigned)P4_ETH_IP_3,
                  P4_ETH_HOSTNAME,
                  (unsigned)P4_ETH_IP_0, (unsigned)P4_ETH_IP_1,
                  (unsigned)P4_ETH_IP_2, (unsigned)P4_ETH_DHCP_POOL_START, (unsigned)P4_ETH_DHCP_POOL_END,
                  (unsigned long)p4EthSpeedMbps,
                  p4EthFullDuplex ? "FULL" : "HALF");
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
