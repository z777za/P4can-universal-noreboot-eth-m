# ESP32-P4-ETH-M 适配说明

本项目已适配微雪 **Waveshare ESP32-P4-ETH / ESP32-P4-ETH-M**（带预焊排针、板载 100Mbps RJ45 以太网 IP101GRI PHY、**无板载 ESP32-C6 Wi-Fi/蓝牙**）。

## 主要改动

1. **自建有线以太网栈 + 内置 DHCP 服务端（`p4_network.h` / `pin_config.h` / `web_api.h`）**
   - 直接基于 ESP-IDF `esp_eth` + `esp_netif`（`ESP_NETIF_DHCP_SERVER`）驱动板载内部 EMAC + `IP101GRI` PHY（`MDC=GPIO31`, `MDIO=GPIO52`, `PHY_RST=GPIO51`, `REF_CLK=GPIO50`, `TX_EN=GPIO49`, `TXD0=34`, `TXD1=35`, `CRS_DV=28`, `RXD0=29`, `RXD1=30`, `EMAC_CLK_EXT_IN`）。
   - **不插网线时 CAN 独立正常运行**：启动流程完全非阻塞，车辆上电后无需连接网线即可正常执行所有 CAN / TLSSC 免重启功能。
   - **即插即用直连访问（固定 IP + 内置 DHCP 服务端 + mDNS）**：
     - 板子固定 IP **`192.168.4.1/24`**，网口内置 **DHCP Server**（分配地址池 `192.168.4.10 – 192.168.4.99`）。
     - 用网线直接连电脑或手机 USB-C 有线网卡后，终端会自动拿到 `192.168.4.x` 的 IP，浏览器直接访问 `http://192.168.4.1` 或 `http://p4can.local` 即可。
     - ⚠️ 请勿将该网口直接插进已有 DHCP 服务的普通家用路由器 LAN 口（避免局域网出现两个 DHCP 服务端）。
2. **修复 CAN 引脚冲突并保护以太网引脚（`pin_config.h` / `can_gpio_pure.h` / 仪表盘）**
   - 原版 `pin_config.h` 中的 `CAN_CHASSIS_TX=50`、`CAN_CHASSIS_RX=49` 与以太网 `REF_CLK/TX_EN` 冲突，已修正为 `22 / 23`。
   - 受保护不可分配给 CAN 的引脚已切换为：`GPIO24–25`（USB CDC/JTAG）与 `GPIO28–31, 34–35, 49–52`（以太网 RMII/PHY）。
3. **禁用蓝牙 S3XY 与 Wi-Fi 中继（`s3xy_ble.h` / `p4_uplink.h` / `P4can-universal-noreboot.ino`）**
   - 因 `ESP32-P4-ETH-M` 无 ESP32-C6，不再调用 `hostedSetPins` / `WiFi` / `BLEDevice::init`，避免启动卡死或崩溃。
   - 如需切回 `ESP32-P4-WIFI6`，只需将 `pin_config.h` 中 `P4CAN_BOARD_ETH_M` 改为 `0`。

## 推荐接线（ESP32-P4-ETH-M 40-Pin 排针）

默认 6 个 CAN 引脚均位于 40-Pin 排针的空闲 GPIO，与以太网 / USB / 音频 / SD 卡无冲突：

| 物理总线 | 控制器 | TX GPIO | RX GPIO |
| --- | --- | --- | --- |
| CAN 1 (BODY / YL: VEHICLE) | TWAI0 | `GPIO20` | `GPIO21` |
| CAN 2 (CHASSIS / YL: BODY) | TWAI1 | `GPIO22` | `GPIO23` |
| CAN 3 (PARTY) | TWAI2 | `GPIO26` | `GPIO27` |

> 使用 3 块 `SN65HVD230`（3.3V 供电，拆除 120Ω 终端电阻，高速模式）。如使用自定义引脚，可在 Web 控制台 **设置 → CAN GPIO** 中修改。

## 编译与烧录设置（Arduino IDE / arduino-cli）

- **ESP32 Arduino Core 版本**：`3.3.12`（注意：上游 TWAI HAL 依赖 `3.3.12`，请勿升级到不兼容版本）
- **Board**：`ESP32P4 Dev Module`
- **Chip Variant**：按你的板子芯片版本选择 `ESP32P4 Rev3 (postv3)` 或 `Rev1 (prev3)`
- **Flash Size**：`32MB (256Mb)`（微雪 ESP32-P4-ETH-M 为 32MB NOR Flash）
- **Partition Scheme**：`app3M_fat9M_16MB` 或 `app5M_fat24M_32MB`
- **PSRAM**：`Enabled`
- **USB Mode**：`Hardware CDC and JTAG`
- **USB CDC On Boot**：`Enabled`
- **Flash Mode**：`QIO`

Windows 命令行一键编译中/英文与 REV1.X / REV3.X 变体（需已安装 `arduino-cli` 及 `esp32:esp32@3.3.12`）：

```powershell
.\Compile-P4-Variants.ps1
```

固件版本号为 `v3.35.3-norestart2-eth`。首次刷写后建议先接网线打开 `http://p4can.local` 或 `http://192.168.4.1` 完成 **车型配置（Vehicle Profile）** 选择，之后拔掉网线装车即可独立运行。
