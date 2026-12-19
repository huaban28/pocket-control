<p align="right">
  <strong>简体中文</strong> · <a href="README.md">English</a>
</p>

# Home Assistant 随身仪表盘

把 AI Passport 变成随身 Home Assistant 仪表盘。它最多用四张清晰卡片展示实体，
自动刷新状态，还可以通过实体按键选择卡片、控制受支持的灯和开关。

本仓库只包含 Home Assistant 应用层、测试、浏览器配网页面，以及接入 AI Passport
官方项目所需的少量补丁；不会重复收录整套上游源码。

## 主要功能

- 用四张卡片集中显示传感器、灯、开关或其他实体。
- 温度、湿度、二氧化碳和 PM2.5 使用紧凑中文标签。
- 浏览器通过加密蓝牙完成配网，无需配套 App。
- 为兼容的酒店、办公区和访客网络提供门户登录引导。
- 通过按键选择、刷新并切换受支持的实体。
- 针对设备屏幕设计的 Home Assistant 风格界面。

## 给设备配网

请用最新版桌面版或 Android Chrome／Edge 打开托管的
[Folo HA 配网页面](https://bytedance.feishuapp.cn/app/app_17dckcnn0s6/)。
Web Bluetooth 要求 HTTPS；iPhone 和 iPad Safari 目前不提供该能力。

配网需要 2.4 GHz Wi-Fi、设备能够访问的 Home Assistant 基础地址、设备专用的
Long-Lived Access Token，以及一至四个实体 ID。请像保护密码一样保护 Token，
不要把真实 Wi-Fi 或 Home Assistant 凭据写入本仓库或受版本控制的默认配置。

## 源码结构

| 路径 | 用途 |
| --- | --- |
| `src/main/` | Home Assistant 仪表盘、配网、门户、界面、字体和截图源码 |
| `tests/` | 配置、布局、配网、门户和截图逻辑的主机测试 |
| `web/provision/` | 浏览器配网体验的源码 |
| `patches/ai-passport-integration.patch` | 对上游入口、构建清单、默认配置和校验脚本的最小改动 |
| `UPSTREAM` | 当前版本使用的官方仓库与准确提交 |

## 从源码构建

请使用 ESP-IDF 5.5.3，并准备固定版本的官方项目干净工作区：

```bash
git clone https://github.com/folotoy/ai-passport.git
git -C ai-passport checkout aa5678cb25a1d02c75dbf5f64da77b104c17b79b

git clone https://github.com/anneviliu/ai-passport-home-assistant.git
./ai-passport-home-assistant/scripts/install.sh ./ai-passport

cd ai-passport
# 请先在当前终端激活 ESP-IDF 5.5.3。
./tools/validate.sh
```

安装脚本会拒绝不同的上游提交或已有未提交改动的工作区。脚本先应用集成补丁，
再把本应用的源码复制到官方项目中。

发布或安装时只能使用校验通过的合并镜像
`build/FoloToy-AI-Passport-full.bin`。USB 刷机时不要整片擦除；必须保留官方项目
定义的设备身份、永久 Recovery，以及开机长按上键五秒进入 Recovery 的路径。

## 按键操作

| 操作 | 结果 |
| --- | --- |
| 短按上键或下键 | 选择已经配置的实体 |
| 短按确认键 | 切换选中的灯或开关 |
| 长按确认键 | 立即刷新全部状态 |
| 长按下键 | 重启进入浏览器配网 |
| 开机时长按上键五秒 | 进入永久 Recovery |

## 隐私与安全

配网数据通过加密蓝牙会话从浏览器直接传给附近设备。配网页面不需要保存凭据的后端，
也不会把 Wi-Fi 密码或 Home Assistant Token 保留在网页存储中。设备本地保存的设置
目前没有使用加密存储，因此能够物理访问设备时，应视为可能同时访问这些凭据。

如果 Token 曾出现在聊天、截图、日志或测试产物中，请在 Home Assistant 中将其撤销，
并在发布前重新配置一个设备专用 Token。

## 上游与许可证

本应用面向 [FoloToy AI Passport](https://github.com/folotoy/ai-passport)
官方项目开发，准确版本记录在 `UPSTREAM` 中。项目使用 MIT License；随附的
思源黑体子集继续采用源码目录内附带的 Open Font License 声明。
