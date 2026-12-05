# P4can-universal-noreboot (ESP32-P4-ETH-M 版)
【纯AI coding 不一定有用，我没板子，没测试，纸上谈兵】
基于 `P4can-universal-noreboot`（上游 `v3.35.3` + `TLSSC` 免重启补丁）适配微雪 **Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M**（带预焊排针、板载 100Mbps RJ45 以太网 IP101GRI PHY、无板载 ESP32-C6 Wi-Fi/蓝牙）。

## 主要特性

- **板载 RJ45 有线以太网访问 Web 控制台（自建 `ESP_NETIF_DHCP_SERVER` 栈）**：
  - 固定 IP **`http://192.168.4.1`**（子网掩码 `255.255.255.0`），并支持 mDNS `http://p4can.local`。
  - **内置 DHCP 服务端**（分配池 `192.168.4.10 – 192.168.4.99`）：网线直连电脑或手机 USB-C 网卡即插即用，自动分配 IP。
- **脱机独立运行**：不插网线时 CAN 总线、TLSSC 免重启与所有车载功能均正常无阻塞运行。
- **引脚防冲突保护**：默认 CAN 引脚使用 `20/21`、`22/23`、`26/27`（全为 40-Pin 排针空闲 GPIO），并保护以太网 RMII/PHY 引脚（`28–31, 34–35, 49–52`）与 USB 引脚（`24–25`）。
- **无 Wi-Fi/BLE 安全隔离**：不调用 ESP-Hosted / Wi-Fi / BLE 协议栈，避免无 C6 芯片导致启动卡死；如需切回 `ESP32-P4-WIFI6`，在 `pin_config.h` 将 `P4CAN_BOARD_ETH_M` 设为 `0` 即可。
- **GitHub Actions 自动编译**：每次推送自动使用 `esp32:esp32@3.3.12` 编译中/英文 × `REV3.X / REV1.X` 的 OTA 与完整烧录 `.bin` 固件（在仓库 **Actions** 页面即可下载 Artifacts）。

## 详细文档

- **ESP32-P4-ETH-M 接线、联网与编译指南**：[README_ETH_M.md](README_ETH_M.md)
- **TLSSC 免重启合并与功能说明**：[MERGE.md](MERGE.md)（English: [MERGE_EN.md](MERGE_EN.md)）
- **上游 v3.35.3 功能说明**：[docs/README-upstream-v3.35.3.md](docs/README-upstream-v3.35.3.md)

## 默认 CAN 接线（ESP32-P4-ETH-M 40-Pin 排针）

| 物理总线 | 控制器 | TX GPIO | RX GPIO |
| --- | --- | --- | --- |
| CAN 1 (BODY / YL: VEHICLE) | TWAI0 | `GPIO20` | `GPIO21` |
| CAN 2 (CHASSIS / YL: BODY) | TWAI1 | `GPIO22` | `GPIO23` |
| CAN 3 (PARTY) | TWAI2 | `GPIO26` | `GPIO27` |

## 开源协议

遵循 GNU GPL v3 or later，详见 [LICENSE](LICENSE)。
