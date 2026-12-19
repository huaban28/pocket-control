<p align="right">
  <a href="README.zh_CN.md">简体中文</a> · <strong>English</strong>
</p>

# Home Assistant Pocket Dashboard

Turn AI Passport into a pocket Home Assistant dashboard. It shows up to four
entities as clear cards, refreshes their states automatically, and lets the
physical buttons select cards or control supported lights and switches.

This repository contains only the Home Assistant application layer, tests,
browser provisioning page, and the small integration patch needed by the
official AI Passport project. It intentionally does not duplicate the complete
upstream source tree.

## Highlights

- Four glanceable cards for sensors, lights, switches, or other entities.
- Compact Chinese labels for temperature, humidity, carbon dioxide, and PM2.5.
- Browser-based encrypted Bluetooth setup with no companion app.
- Guided captive-portal login for compatible hotel, office, and guest networks.
- Button controls for selection, refresh, and supported entity toggles.
- A Home Assistant-inspired interface designed for the device display.

## Set up a device

Open the hosted [Folo HA provisioning page](https://bytedance.feishuapp.cn/app/app_17dckcnn0s6/)
in a current desktop or Android Chrome or Edge browser. Web Bluetooth requires
HTTPS and is not available in iPhone or iPad Safari.

You will need a 2.4 GHz Wi-Fi network, a reachable Home Assistant base URL, a
device-specific Long-Lived Access Token, and one to four entity IDs. Treat the
token like a password. Never add real Wi-Fi or Home Assistant credentials to
this repository or to tracked build defaults.

## Source layout

| Path | Purpose |
| --- | --- |
| `src/main/` | Home Assistant dashboard, provisioning, portal, UI, font, and screenshot sources |
| `tests/` | Host-side tests for configuration, layout, provisioning, portal, and screenshot logic |
| `web/provision/` | Source for the browser provisioning experience |
| `patches/ai-passport-integration.patch` | Minimal changes to the upstream entry point, build list, defaults, and validation |
| `UPSTREAM` | Exact official repository and commit used by this release |

## Build from source

Use ESP-IDF 5.5.3 and a clean checkout of the pinned official project:

```bash
git clone https://github.com/folotoy/ai-passport.git
git -C ai-passport checkout aa5678cb25a1d02c75dbf5f64da77b104c17b79b

git clone https://github.com/anneviliu/ai-passport-home-assistant.git
./ai-passport-home-assistant/scripts/install.sh ./ai-passport

cd ai-passport
# Activate ESP-IDF 5.5.3 in this shell first.
./tools/validate.sh
```

The installer refuses a different upstream commit or a dirty checkout. It
applies the integration patch and then copies only this application's source
files into the official project.

Publish or install only the verified merged image generated as
`build/FoloToy-AI-Passport-full.bin`. Do not erase the whole device when
flashing; preserve the device identity, permanent Recovery system, and the
five-second UP-button Recovery path defined by the official project.

## Controls

| Action | Result |
| --- | --- |
| Press UP or DOWN | Select a configured entity |
| Press OK | Toggle the selected light or switch |
| Hold OK | Refresh all states immediately |
| Hold DOWN | Restart into browser setup |
| Hold UP for five seconds during boot | Enter permanent Recovery |

## Privacy and security

Provisioning data travels directly from the browser to the nearby device over
an encrypted Bluetooth session. The browser page does not require a credential
backend or retain the Wi-Fi password and Home Assistant token in page storage.
Saved device settings are not currently protected by encrypted local storage,
so physical access to the device must be treated as access to those credentials.

If a token appears in chat, a screenshot, a log, or a test artifact, revoke it
in Home Assistant and provision a new device-specific token before release.

## Upstream and license

This application targets the official
[FoloToy AI Passport](https://github.com/folotoy/ai-passport) project at the
commit recorded in `UPSTREAM`. The project is released under the MIT License;
the bundled Source Han Sans subset retains its included Open Font License notice.
