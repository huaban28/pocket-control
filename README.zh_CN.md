<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# Pocket Control

**把 FoloToy AI Passport（ESP32-C3）变成口袋里的 Home Assistant 遥控器，可选 Android 配套应用 Pocket Link。**

Pocket Control 利用 AI Passport 的小屏幕和三个实体按键（上 / OK / 下），做成一个一眼能看清、按房间浏览的 Home Assistant 控制器。在家里走动时，不用解锁手机、不用打开 Home Assistant App，就能看灯、温度、水流、EV 充电和谁在家，也能直接开关灯。

两种工作方式：

- **Wi-Fi 模式** —— Passport 在本地网络里直连 Home Assistant。
- **手机模式（Pocket Link）** —— 没有 Wi-Fi 或不在家时，Passport 通过蓝牙 LE 连 Android 手机，手机经 Tailscale VPN 把请求转发给 Home Assistant。

> **状态：** v1.2.0，源码发布。v1.2.0 新增：加密保存 token、自动重连、蓝牙断开八秒后自动切回 Wi-Fi（Pocket Link 0.3；v1.1.0 加入省电模式和两台 Passport 独立连接）。本仓库包含应用覆盖层、Android 配套应用、模板和测试——没有预编译固件或 APK，需自行从源码构建（见英文 README 的 Build from source）。固件和配套应用请用同一版本构建，保证蓝牙协议一致。

Pocket Control 基于 [AI Passport Home Assistant dashboard](https://github.com/anneviliu/ai-passport-home-assistant) 和官方 [FoloToy AI Passport](https://github.com/folotoy/ai-passport) 板级项目（固定版本见 [UPSTREAM](UPSTREAM)）。浏览器配网和署名见[原始设置指南](UPSTREAM-README.md)；仪表盘行为以本文和英文 README 为准。

## 截图

<p align="center">
  <img src="docs/images/overview.svg?v=3" width="300" height="363" alt="Pocket Control 首页总览：1 盏灯亮、室外 70.0 °F、水流 0 gal/min、EV 未连接">
  <br>
  <em>首页总览——灯、室外温度、水流和 EV 状态一眼看清。长按 OK 关闭全屋灯。</em>
</p>

| 房间分组 | 房间控制 |
| --- | --- |
| <p align="center"><img src="docs/images/rooms.svg?v=3" width="300" height="363" alt="房间与系统分组列表"></p> | <p align="center"><img src="docs/images/living-dining.svg?v=3" width="300" height="363" alt="客厅与餐厅分组"></p> |
| 21 个房间和系统分组，按实体名自动分类。 | OK 开关单个灯；长按上键返回。 |

## 主要功能

- **四卡片首页总览** —— 亮着的灯、室外（或室内）温度、水流（或在家人数）、EV 充电状态（或室内温度），由 Home Assistant 模板实时计算。
- **21 个房间和系统分组** —— 灯、开关、传感器、空调、媒体播放器、门锁、窗帘、风扇等按实体名自动分类，不用维护逐个实体的配置清单。
- **真控制，不只是看数** —— 在设备上开关灯和开关；有防误触手势可关闭**全屋**灯。
- **热泵页面** —— 模式/活动、目标温度或范围、室内外温度及相关传感器。
- **离开家里 Wi-Fi 也能用** —— Pocket Link 经蓝牙 + Tailscale 转发，也是 Wi-Fi 启动失败时的自动兜底。
- **记住且加密** —— 可选 token 保存，用 Android Keystore 密钥加密、存在应用的 no-backup 目录、绑定服务器地址；会话中断自动重连；蓝牙连续断开八秒的 Passport 自动切回已保存的 Wi-Fi。
- **一台手机，两台 Passport** —— Pocket Link 同时维护两条独立蓝牙连接，连同一台 Home Assistant；每台 Passport 可用各自 token（或共享）、自定义名称、暂停/恢复/重连。
- **省电模式** —— 30 秒调暗到 10%，2 分钟关背光，15 分钟深度睡眠；按上键唤醒。接 USB 数据主机或手动常亮时保持显示。
- **桌面模拟器** —— 刷机前先在电脑上预览和点按仪表盘，可用演示数据，也可连你真实的 Home Assistant。
- **无云账号** —— 浏览器经加密蓝牙配网；设备和手机只和*你的* Home Assistant 通信。

## 工作原理

```text
Wi-Fi 模式
  AI Passport ── Wi-Fi (2.4 GHz) ──▶ Home Assistant REST + 模板 API

手机模式
  AI Passport ── 蓝牙 LE ──▶ Android 手机 (Pocket Link)
                                │  Tailscale VPN
                                ▼
                            Home Assistant 模板 API
```

房间列表和总览卡片不是写死的实体清单。固件和配套应用把 Home Assistant [Jinja 模板](https://www.home-assistant.io/docs/configuration/templating/)发到 `/api/template`，Home Assistant 按当前状态求值，返回适合 Passport 屏幕和内存的小结果（一次四行）。分类按实体 ID 和友好名称的关键词匹配——比如名字里有 `kitchen` 的进 **Kitchen & Media Room**。在 Home Assistant 里改名，下次刷新就换组，设备上什么都不用改。

Passport 与 Pocket Link 之间的蓝牙帧用由 Home Assistant token 派生的密钥密封，所以手机必须填**与 Passport 相同**的 token。

## 要求

| 部件 | 要求 |
| --- | --- |
| 设备 | FoloToy AI Passport（ESP32-C3），刷入本仓库构建的固件 |
| Home Assistant | 可达的实例（本地 URL 或 HTTPS）和**长期访问 token**（Home Assistant → 个人资料 → 安全 → 长期访问 token） |
| Wi-Fi | 能到达 Home Assistant 的 2.4 GHz 网络（ESP32-C3 没有 5 GHz） |
| 配网 | 当前桌面或 Android Chrome/Edge（Web Bluetooth over HTTPS；iPhone/iPad Safari 不能配网） |
| Pocket Link（可选） | Android 13+ 手机，蓝牙开，Tailscale 已连并能路由到 Home Assistant 主机 |
| 构建 | 固件 ESP-IDF 5.5.3；配套应用 Android SDK 36 + JDK 17/21 + Gradle 8.13；模板/模拟器 Python 3 + Jinja2 |

## 快速开始

1. **构建并刷入固件** —— 按英文 README 的 Build from source。先确认板子的实际分区表并备份原固件（见 [RELEASE.md](RELEASE.md)）。不要刷未经验证的合并镜像，不要整机擦除——官方项目在设备上保留身份和永久 Recovery 路径。
2. **给 Passport 配网** —— 在桌面/Android Chrome 或 Edge 打开[原始设置指南](UPSTREAM-README.md)的配网页面，蓝牙连接设备，填入 2.4 GHz Wi-Fi、Home Assistant 基础 URL、长期访问 token（像密码一样保护，最好用可撤销的设备专用 token），以及最多四个实体 ID。
3. **选仪表盘模式** —— 第一个实体槽位决定模式：**房间仪表盘（推荐）**第一个槽位恰好填 `sun.sun`、其余留空（`sun.sun` 只是模式标记，总览和房间由模板对全部实体构建）；**收藏模式**填一到四个真实实体 ID，每个成为一张卡片，灯和开关可切换、其他域只读（这是上游原始行为）。
4. **使用** —— 可选设置 Pocket Link，在离开家里 Wi-Fi 时使用。

## 安全与隐私

- 不要把真实 Wi-Fi 或 Home Assistant 凭据写入本仓库或受版本控制的默认配置。
- 每台设备保留自己的原始 flash 备份和校验和，单独存放；Android 签名密钥保存在 Git 之外。
- 不要分发私人设置、固件转储或凭据。刷机前核对板子身份、备份校验和、分区表和应用镜像（见 [RELEASE.md](RELEASE.md)）。

## 源码结构

| 路径 | 用途 |
| --- | --- |
| `src/main/` | Home Assistant 仪表盘、配网、门户、界面、字体和截图源码 |
| `companion/` | Pocket Link Android 配套应用 |
| `tests/` | 配置、布局、配网、门户和截图逻辑的主机测试 |
| `web/provision/` | 浏览器配网体验的源码 |
| `patches/ai-passport-integration.patch` | 对上游入口、构建清单、默认配置和校验脚本的最小改动 |
| `UPSTREAM` | 当前版本使用的官方仓库与准确提交 |
| `RELEASE.md` | 版本说明、验证情况与备份/恢复注意事项 |

完整日常使用、Pocket Link 设置、构建和故障排查见[英文 README](README.md)。
