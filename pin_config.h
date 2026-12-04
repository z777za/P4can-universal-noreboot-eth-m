#pragma once
// Target board selection:
//   1 = Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M (IP101GRI 100Mbps RJ45 Ethernet, no C6 Wi-Fi/BLE)
//   0 = Waveshare ESP32-P4-WIFI6 (ESP32-C6/C5 ESP-Hosted over SDIO)
#ifndef P4CAN_BOARD_ETH_M
#define P4CAN_BOARD_ETH_M 1
#endif

// Default CAN GPIOs (all 6 pins are free user GPIOs on the ESP32-P4-ETH-M 2x20 header).
// Note: GPIO49/GPIO50 are reserved by Ethernet RMII (TX_EN / REF_CLK) on ESP32-P4-ETH-M.
#define CAN_BODY_TX    20
#define CAN_BODY_RX    21
#define CAN_CHASSIS_TX 22
#define CAN_CHASSIS_RX 23
#define CAN_PARTY_TX   26
#define CAN_PARTY_RX   27

#if P4CAN_BOARD_ETH_M
// Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M onboard Ethernet PHY (IP101GRI RMII)
#define P4_ETH_PHY_ADDR      1
#define P4_ETH_PHY_MDC       31
#define P4_ETH_PHY_MDIO      52
#define P4_ETH_PHY_POWER     51
#define P4_ETH_RMII_CRS_DV   28
#define P4_ETH_RMII_RXD0     29
#define P4_ETH_RMII_RXD1     30
#define P4_ETH_RMII_TXD0     34
#define P4_ETH_RMII_TXD1     35
#define P4_ETH_RMII_TX_EN    49
#define P4_ETH_RMII_REF_CLK  50

// Static IP 192.168.4.1/24 + built-in DHCP server (pool 192.168.4.10 - 192.168.4.99) + mDNS
#define P4_ETH_HOSTNAME        "p4can"
#define P4_ETH_IP_0            192
#define P4_ETH_IP_1            168
#define P4_ETH_IP_2            4
#define P4_ETH_IP_3            1
#define P4_ETH_DHCP_POOL_START 10
#define P4_ETH_DHCP_POOL_END   99
#else
// Legacy Waveshare ESP32-P4-WIFI6 (ESP-Hosted C6 over SDIO)
#define HOSTED_CLK 18
#define HOSTED_CMD 19
#define HOSTED_D0 14
#define HOSTED_D1 15
#define HOSTED_D2 16
#define HOSTED_D3 17
#define HOSTED_RESET 54
//DELETE THIS FOR C5
#define HOSTED_C6_BOOT 6
#endif
