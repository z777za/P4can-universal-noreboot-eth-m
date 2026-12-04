#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "pin_config.h"

#if P4CAN_BOARD_ETH_M
using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;
constexpr esp_err_t ESP_ERR_INVALID_STATE = 0x103;
constexpr esp_err_t ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED = 0x5004;

using esp_event_base_t = const char *;
static const char *ETH_EVENT = "ETH_EVENT";
constexpr int32_t ESP_EVENT_ANY_ID = -1;
enum { ETHERNET_EVENT_START = 0, ETHERNET_EVENT_STOP, ETHERNET_EVENT_CONNECTED, ETHERNET_EVENT_DISCONNECTED };

struct esp_ip4_addr_t { uint32_t addr = 0; };
#define IP4_ADDR(ipaddr, a, b, c, d) ((ipaddr)->addr = ((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))
struct esp_netif_ip_info_t { esp_ip4_addr_t ip, netmask, gw; };
struct dhcps_lease_t { bool enable = false; esp_ip4_addr_t start_ip, end_ip; };

enum esp_netif_flags_t {
  ESP_NETIF_DHCP_CLIENT = 1 << 0,
  ESP_NETIF_DHCP_SERVER = 1 << 1,
  ESP_NETIF_FLAG_AUTOUP = 1 << 2
};
enum { ESP_NETIF_OP_SET = 1 };
enum { ESP_NETIF_REQUESTED_IP_ADDRESS = 50 };

struct esp_netif_inherent_config_t {
  esp_netif_flags_t flags = ESP_NETIF_DHCP_CLIENT;
  esp_netif_ip_info_t *ip_info = nullptr;
  uint32_t get_ip_event = 1;
  uint32_t lost_ip_event = 2;
  const char *if_key = "ETH_DEF";
  const char *if_desc = "eth";
};
#define ESP_NETIF_INHERENT_DEFAULT_ETH() esp_netif_inherent_config_t{}
static const void *ESP_NETIF_NETSTACK_DEFAULT_ETH = (const void *)1;
struct esp_netif_config_t { const esp_netif_inherent_config_t *base; const void *driver; const void *stack; };
struct esp_netif_t {
  esp_netif_flags_t flags{};
  esp_netif_ip_info_t ip{};
  dhcps_lease_t lease{};
  bool dhcpsRunning = false;
  std::string hostname;
};

struct esp_eth_mac_t { void (*del)(esp_eth_mac_t *) = [](esp_eth_mac_t *m) { delete m; }; };
struct esp_eth_phy_t { int addr = 0; void (*del)(esp_eth_phy_t *) = [](esp_eth_phy_t *p) { delete p; }; };
using esp_eth_handle_t = void *;
struct eth_mac_config_t {};
enum emac_rmii_clock_mode_t { EMAC_CLK_EXT_IN = 0 };
enum emac_rmii_clock_gpio_t { EMAC_CLK_IN_GPIO = 50 };
struct eth_esp32_emac_config_t {
  struct { int mdc_num = 0, mdio_num = 0; } smi_gpio;
  struct { struct { emac_rmii_clock_mode_t clock_mode = EMAC_CLK_EXT_IN; emac_rmii_clock_gpio_t clock_gpio = EMAC_CLK_IN_GPIO; } rmii; } clock_config;
  struct { struct { int tx_en_num = 0, txd0_num = 0, txd1_num = 0, crs_dv_num = 0, rxd0_num = 0, rxd1_num = 0; } rmii; } emac_dataif_gpio;
};
struct eth_phy_config_t { int phy_addr = 1; int reset_gpio_num = -1; };
struct esp_eth_config_t { esp_eth_mac_t *mac; esp_eth_phy_t *phy; };
enum eth_speed_t { ETH_SPEED_10M = 0, ETH_SPEED_100M = 1 };
enum eth_duplex_t { ETH_DUPLEX_HALF = 0, ETH_DUPLEX_FULL = 1 };
enum { ETH_CMD_G_MAC_ADDR = 1, ETH_CMD_G_SPEED = 2, ETH_CMD_G_DUPLEX_MODE = 3 };
#define ESP_ETH_PHY_ADDR_AUTO (-1)
#define ETH_MAC_DEFAULT_CONFIG() eth_mac_config_t{}
#define ETH_ESP32_EMAC_DEFAULT_CONFIG() eth_esp32_emac_config_t{}
#define ETH_PHY_DEFAULT_CONFIG() eth_phy_config_t{}
#define ETH_DEFAULT_CONFIG(m, p) esp_eth_config_t{m, p}

struct String : std::string {
  String() = default;
  String(const char *s) : std::string(s ? s : "") {}
  String(const std::string &s) : std::string(s) {}
};

static std::vector<std::string> calls;
static void (*registeredEthCb)(void *, esp_event_base_t, int32_t, void *) = nullptr;
static esp_netif_t fakeNetifInstance;
static int fakeEthHandleSentinel = 1;
static int fakeEthGlueSentinel = 1;

static esp_err_t esp_netif_init() { calls.push_back("netif_init"); return ESP_OK; }
static esp_err_t esp_event_loop_create_default() { calls.push_back("event_loop"); return ESP_ERR_INVALID_STATE; }
static esp_err_t esp_event_handler_register(esp_event_base_t base, int32_t, void (*cb)(void *, esp_event_base_t, int32_t, void *), void *) {
  assert(base == ETH_EVENT);
  registeredEthCb = cb;
  calls.push_back("event_reg");
  return ESP_OK;
}
static esp_netif_t *esp_netif_new(const esp_netif_config_t *cfg) {
  assert((cfg->base->flags & ESP_NETIF_DHCP_SERVER) != 0);
  assert((cfg->base->flags & ESP_NETIF_DHCP_CLIENT) == 0);
  fakeNetifInstance.flags = cfg->base->flags;
  calls.push_back("netif_new");
  return &fakeNetifInstance;
}
static esp_err_t esp_netif_dhcps_stop(esp_netif_t *n) { n->dhcpsRunning = false; calls.push_back("dhcps_stop"); return ESP_OK; }
static esp_err_t esp_netif_dhcps_start(esp_netif_t *n) { n->dhcpsRunning = true; calls.push_back("dhcps_start"); return ESP_OK; }
static esp_err_t esp_netif_set_ip_info(esp_netif_t *n, const esp_netif_ip_info_t *info) { n->ip = *info; calls.push_back("set_ip"); return ESP_OK; }
static esp_err_t esp_netif_dhcps_option(esp_netif_t *n, int, int opt, const void *val, size_t sz) {
  assert(opt == ESP_NETIF_REQUESTED_IP_ADDRESS && sz == sizeof(dhcps_lease_t));
  n->lease = *reinterpret_cast<const dhcps_lease_t *>(val);
  calls.push_back("dhcps_lease");
  return ESP_OK;
}
static esp_err_t esp_netif_set_hostname(esp_netif_t *n, const char *h) { n->hostname = h; return ESP_OK; }
static esp_eth_mac_t *esp_eth_mac_new_esp32(const eth_esp32_emac_config_t *emac, const eth_mac_config_t *) {
  assert(emac->smi_gpio.mdc_num == 31 && emac->smi_gpio.mdio_num == 52);
  assert(emac->clock_config.rmii.clock_mode == EMAC_CLK_EXT_IN && emac->clock_config.rmii.clock_gpio == 50);
  assert(emac->emac_dataif_gpio.rmii.tx_en_num == 49 && emac->emac_dataif_gpio.rmii.txd0_num == 34 && emac->emac_dataif_gpio.rmii.txd1_num == 35);
  assert(emac->emac_dataif_gpio.rmii.crs_dv_num == 28 && emac->emac_dataif_gpio.rmii.rxd0_num == 29 && emac->emac_dataif_gpio.rmii.rxd1_num == 30);
  calls.push_back("mac_new");
  return new esp_eth_mac_t{};
}
static esp_eth_phy_t *esp_eth_phy_new_ip101(const eth_phy_config_t *cfg) {
  assert(cfg->reset_gpio_num == 51);
  calls.push_back(cfg->phy_addr == 1 ? "phy_1" : "phy_auto");
  return new esp_eth_phy_t{cfg->phy_addr};
}
static esp_err_t esp_eth_driver_install(const esp_eth_config_t *cfg, esp_eth_handle_t *out) {
  if (cfg->phy->addr == 1) return ESP_FAIL; // exercise fallback to ESP_ETH_PHY_ADDR_AUTO
  *out = &fakeEthHandleSentinel;
  calls.push_back("eth_install");
  return ESP_OK;
}
static void *esp_eth_new_netif_glue(esp_eth_handle_t) { calls.push_back("glue"); return &fakeEthGlueSentinel; }
static esp_err_t esp_netif_attach(esp_netif_t *, void *) { calls.push_back("attach"); return ESP_OK; }
static esp_err_t esp_eth_start(esp_eth_handle_t) { calls.push_back("eth_start"); return ESP_OK; }
static esp_err_t esp_eth_ioctl(esp_eth_handle_t, int cmd, void *data) {
  if (cmd == ETH_CMD_G_MAC_ADDR) {
    uint8_t *m = (uint8_t *)data; m[0]=0xAA; m[1]=0xBB; m[2]=0xCC; m[3]=0xDD; m[4]=0x12; m[5]=0x34;
  } else if (cmd == ETH_CMD_G_SPEED) {
    *(eth_speed_t *)data = ETH_SPEED_100M;
  } else if (cmd == ETH_CMD_G_DUPLEX_MODE) {
    *(eth_duplex_t *)data = ETH_DUPLEX_FULL;
  }
  return ESP_OK;
}

struct FakeMDNS {
  bool begin(const char *h) { calls.push_back(std::string("mdns_begin:") + h); return true; }
  void addService(const char *s, const char *p, uint16_t port) { calls.push_back(std::string("mdns_svc:") + s + "/" + p + ":" + std::to_string(port)); }
  void end() { calls.push_back("mdns_end"); }
} MDNS;
struct FakeSerial { template <typename... Args> void printf(const char *, Args...) {} } Serial;
#include "p4_network.h"

int main() {
  assert(!p4NetworkAllowsBle());
  assert(p4NetworkPrepare());
  assert(p4NetworkPinsReady && !p4NetworkAllowsBle());
  assert(registeredEthCb != nullptr);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_DHCPS_WAIT_LINK"));
  assert(fakeNetifInstance.dhcpsRunning);
  assert(fakeNetifInstance.ip.ip.addr == ((192u << 24) | (168u << 16) | (4u << 8) | 1u));
  assert(fakeNetifInstance.lease.enable);
  assert(fakeNetifInstance.lease.start_ip.addr == ((192u << 24) | (168u << 16) | (4u << 8) | 10u));
  assert(fakeNetifInstance.lease.end_ip.addr == ((192u << 24) | (168u << 16) | (4u << 8) | 99u));

  registeredEthCb(nullptr, ETH_EVENT, ETHERNET_EVENT_START, nullptr);
  assert(p4EthStarted && p4EthMac[4] == 0x12 && p4EthMac[5] == 0x34);

  registeredEthCb(nullptr, ETH_EVENT, ETHERNET_EVENT_CONNECTED, nullptr);
  p4NetworkLoop();
  assert(p4EthLinkUp && p4EthSpeedMbps == 100 && p4EthFullDuplex && p4EthMdnsActive);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_DHCPS_READY"));
  assert(p4NetworkIpString() == "192.168.4.1");
  assert(!p4NetworkAllowsBle());

  registeredEthCb(nullptr, ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, nullptr);
  p4NetworkLoop();
  assert(!p4EthLinkUp && !p4EthMdnsActive && fakeNetifInstance.dhcpsRunning);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_DHCPS_WAIT_LINK"));

  puts("PASS: ESP32-P4-ETH-M custom esp_netif + IP101 + static 192.168.4.1/24 + DHCPS (10-99) + mDNS + BLE lockout");
}
#else
constexpr int INPUT=0, WIFI_AP=2;
static std::vector<std::string> calls;
static bool pinsOk=true,modeOk=true,addressOk=true,apOk=true;
void pinMode(int pin,int mode){assert(pin==6&&mode==INPUT);calls.push_back("boot-input");}
bool hostedSetPins(int c,int m,int d0,int d1,int d2,int d3,int reset){
 assert(c==18&&m==19&&d0==14&&d1==15&&d2==16&&d3==17&&reset==54);
 calls.push_back("pins");return pinsOk;
}
void hostedGetHostVersion(uint32_t*a,uint32_t*b,uint32_t*c){*a=2;*b=6;*c=1;calls.push_back("host-version");}
void hostedGetSlaveVersion(uint32_t*a,uint32_t*b,uint32_t*c){*a=2;*b=6;*c=0;calls.push_back("c6-version");}
struct IPAddress {
 uint8_t a,b,c,d;
 IPAddress(uint8_t a,uint8_t b,uint8_t c,uint8_t d):a(a),b(b),c(c),d(d){}
};
struct FakeWiFi {
 bool mode(int mode){assert(mode==WIFI_AP);calls.push_back("mode");return modeOk;}
 bool softAPConfig(IPAddress ip,IPAddress gateway,IPAddress mask){
  assert(ip.a==192&&ip.b==168&&ip.c==4&&ip.d==1);
  assert(gateway.a==192&&gateway.b==168&&gateway.c==4&&gateway.d==1);
  assert(mask.a==255&&mask.b==255&&mask.c==255&&mask.d==0);
  calls.push_back("address");return addressOk;
 }
 bool softAP(const char *ssid,const char *password){
  assert(!strcmp(ssid,"saved-network")&&!strcmp(password,"saved-password"));
  calls.push_back("ap");return apOk;
 }
} WiFi;
static bool p4UplinkWanted(){return false;}
#include "p4_network.h"
static void reset(){
 calls.clear();pinsOk=modeOk=addressOk=apOk=true;
 p4NetworkPinsReady=p4NetworkWifiStarted=p4NetworkApStarted=false;
 p4NetworkPhase=P4_NET_NOT_STARTED;
}
int main(){
 reset();assert(!p4NetworkAllowsBle());assert(p4NetworkPrepare());
 assert(p4NetworkStartAp("saved-network","saved-password"));
 const std::vector<std::string> sequence={"boot-input","pins","mode","host-version","c6-version","address","ap"};
 assert(calls==sequence&&p4NetworkAllowsBle());assert(!strcmp(p4NetworkPhaseName(),"READY"));
 calls.clear();assert(p4NetworkStartAp("saved-network","saved-password"));
 assert(calls==std::vector<std::string>({"address","ap"})); // No Hosted restart on settings changes.
 reset();pinsOk=false;assert(!p4NetworkPrepare());assert(!p4NetworkStartAp("saved-network","saved-password"));
 assert(calls.size()==2&&!p4NetworkAllowsBle());assert(p4NetworkPhase==P4_NET_PINS_FAILED);
 reset();assert(p4NetworkPrepare());modeOk=false;assert(!p4NetworkStartAp("saved-network","saved-password"));
 assert(calls.back()=="mode"&&!p4NetworkAllowsBle());assert(p4NetworkPhase==P4_NET_WIFI_FAILED);
 modeOk=true;addressOk=false;assert(!p4NetworkStartAp("saved-network","saved-password"));
 assert(calls.back()=="address"&&!p4NetworkAllowsBle());assert(p4NetworkPhase==P4_NET_ADDRESS_FAILED);
 addressOk=true;apOk=false;assert(!p4NetworkStartAp("saved-network","saved-password"));
 assert(p4NetworkPhase==P4_NET_AP_FAILED&&!p4NetworkAllowsBle());
 apOk=true;assert(p4NetworkStartAp("saved-network","saved-password")&&p4NetworkAllowsBle());
 puts("PASS: reference Hosted sequence, GPIO6 input, fixed IP, all failure stages, retries, preserved credentials and BLE admission");
}
#endif
