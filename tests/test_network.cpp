#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "pin_config.h"

#if P4CAN_BOARD_ETH_M
enum eth_phy_type_t { ETH_PHY_TLK110 = 1 };
#define ETH_PHY_IP101 ETH_PHY_TLK110
#define ESP_ETH_PHY_ADDR_AUTO (-1)
enum emac_rmii_clock_mode_t { EMAC_CLK_EXT_IN = 0 };
enum arduino_event_id_t {
  ARDUINO_EVENT_ETH_START = 1,
  ARDUINO_EVENT_ETH_CONNECTED,
  ARDUINO_EVENT_ETH_GOT_IP,
  ARDUINO_EVENT_ETH_LOST_IP,
  ARDUINO_EVENT_ETH_DISCONNECTED,
  ARDUINO_EVENT_ETH_STOP
};
static uint32_t fakeNowMs = 0;
static uint32_t millis() { return fakeNowMs; }
struct String : std::string {
  String() = default;
  String(const char *s) : std::string(s ? s : "") {}
  String(const std::string &s) : std::string(s) {}
};
struct IPAddress {
  uint8_t a = 0, b = 0, c = 0, d = 0;
  IPAddress() = default;
  explicit IPAddress(uint32_t v) : a(v & 0xff), b((v >> 8) & 0xff), c((v >> 16) & 0xff), d((v >> 24) & 0xff) {}
  IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) : a(a), b(b), c(c), d(d) {}
  bool operator==(const IPAddress &o) const { return a == o.a && b == o.b && c == o.c && d == o.d; }
  String toString() const {
    char buf[24];
    snprintf(buf, sizeof(buf), "%u.%u.%u.%u", a, b, c, d);
    return String(buf);
  }
};
static std::vector<std::string> calls;
static void (*registeredEventCb)(arduino_event_id_t) = nullptr;
struct FakeNetwork {
  void onEvent(void (*cb)(arduino_event_id_t)) { registeredEventCb = cb; calls.push_back("onEvent"); }
} Network;
static bool ethBeginAddr1Ok = true, ethBeginAutoOk = true, ethConfigOk = true;
static IPAddress ethCurrentIp(0, 0, 0, 0);
struct FakeETH {
  bool begin(eth_phy_type_t type, int32_t addr, int mdc, int mdio, int power, emac_rmii_clock_mode_t clk) {
    assert(type == ETH_PHY_IP101 && mdc == 31 && mdio == 52 && power == 51 && clk == EMAC_CLK_EXT_IN);
    calls.push_back(addr == 1 ? "eth-begin-1" : "eth-begin-auto");
    return addr == 1 ? ethBeginAddr1Ok : ethBeginAutoOk;
  }
  bool setHostname(const char *h) { calls.push_back(std::string("host:") + h); return true; }
  bool config(IPAddress ip, IPAddress, IPAddress, IPAddress = IPAddress((uint32_t)0)) {
    calls.push_back(std::string("config:") + ip.toString());
    if (!ethConfigOk) return false;
    ethCurrentIp = ip;
    return true;
  }
  IPAddress localIP() const { return ethCurrentIp; }
  uint8_t linkSpeed() const { return 100; }
  bool fullDuplex() const { return true; }
  void macAddress(uint8_t *mac) const { mac[0]=0xAA; mac[1]=0xBB; mac[2]=0xCC; mac[3]=0xDD; mac[4]=0x12; mac[5]=0x34; }
} ETH;
struct FakeMDNS {
  bool begin(const char *h) { calls.push_back(std::string("mdns-begin:") + h); return true; }
  void addService(const char *svc, const char *proto, uint16_t port) {
    calls.push_back(std::string("mdns-svc:") + svc + "/" + proto + ":" + std::to_string(port));
  }
  void end() { calls.push_back("mdns-end"); }
} MDNS;
struct FakeSerial {
  template <typename... Args> void printf(const char *, Args...) {}
} Serial;
#include "p4_network.h"

int main() {
  assert(!p4NetworkAllowsBle());
  assert(p4NetworkPrepare());
  assert(p4NetworkPinsReady && !p4NetworkAllowsBle());
  assert(registeredEventCb != nullptr);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_WAITING_LINK"));

  // Cable plugged into laptop (no DHCP server) -> fallback to 192.168.4.1 after timeout
  registeredEventCb(ARDUINO_EVENT_ETH_START);
  fakeNowMs = 1000;
  registeredEventCb(ARDUINO_EVENT_ETH_CONNECTED);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_DHCP_PENDING"));
  fakeNowMs = 6999;
  p4NetworkLoop();
  assert(!p4EthStaticFallback && !p4EthHasIp);
  fakeNowMs = 7000;
  p4NetworkLoop();
  assert(p4EthStaticFallback && p4EthHasIp && p4EthMdnsActive);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_READY_STATIC"));
  assert(p4NetworkIpString() == "192.168.4.1");

  // Unplug cable -> clears static IP back to DHCP and stops mDNS
  registeredEventCb(ARDUINO_EVENT_ETH_DISCONNECTED);
  p4NetworkLoop();
  assert(!p4EthStaticFallback && !p4EthMdnsActive && !p4EthHasIp);
  assert(ethCurrentIp == IPAddress(0, 0, 0, 0));

  // Plug into router -> DHCP assigns IP before timeout
  fakeNowMs = 10000;
  registeredEventCb(ARDUINO_EVENT_ETH_CONNECTED);
  ethCurrentIp = IPAddress(192, 168, 1, 88);
  registeredEventCb(ARDUINO_EVENT_ETH_GOT_IP);
  p4NetworkLoop();
  assert(!p4EthStaticFallback && p4EthHasIp && p4EthMdnsActive);
  assert(!strcmp(p4NetworkPhaseName(), "ETH_READY_DHCP"));
  assert(p4NetworkIpString() == "192.168.1.88");
  assert(!p4NetworkAllowsBle());

  puts("PASS: ESP32-P4-ETH-M IP101 init, DHCP, 192.168.4.1 static fallback, mDNS, and BLE lockout");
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
