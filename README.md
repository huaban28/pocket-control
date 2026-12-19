# Pocket Control

A Home Assistant remote for the FoloToy AI Passport (ESP32-C3) with an optional Android companion, Pocket Link. Local release v1.0.0. Based on the [AI Passport Home Assistant dashboard](https://github.com/anneviliu/ai-passport-home-assistant) and the board revision in [UPSTREAM](UPSTREAM). See the [original setup guide](UPSTREAM-README.md) for provisioning and attribution. The controls below supersede its dashboard instructions.

## Daily use

For the room dashboard configure only `sun.sun` in the first entity slot and leave the other three empty. Other configurations enter the original favorites mode. The dashboard uses templates to show lights, temperature, water or occupancy, and EV or indoor readings. Flume flow is retained. Leak and high-flow warnings are filtered on this display only.

| Gesture on the room dashboard | Result |
| --- | --- |
| Tap Up or Down | Select a card or row |
| Tap OK on a card | Wi-Fi opens details. Bluetooth expands or collapses the card |
| Hold Up | Open rooms, or go back one level |
| Tap OK inside rooms | Open a room, toggle the selected light or switch immediately, or refresh a sensor |
| Hold OK on Lights, then press OK | Turn off **all** HA lights. Either arrow cancels |
| Hold OK on the fourth card | Restart into phone mode or return to Wi-Fi |
| Hold Down on the dashboard | Request setup on restart |

## Pocket Link

1. Connect your Android phone to Tailscale and enable Bluetooth. Verify Home Assistant works from the phone.
2. Open Pocket Link. Use a trusted HTTPS origin or your own NAS Tailscale IPv4 address without a port. The IP option uses HTTP port 8123 through the VPN. The app checks for an active VPN but cannot verify its provider. Confirm the destination is routed by Tailscale.
3. Enter the **same** long-lived HA token used by the Passport. Grant Nearby devices access, allow notifications for visibility, and tap Connect Passport. Keep the token private.
4. Hold OK on card four to enter phone mode. This mode is also the fallback when Wi-Fi fails at startup. With the phone connected, hold Up for the 21 room groups. Heat Pump is a readings page.
5. The foreground service continues when the app is minimized and retries after a disconnect. Stop link ends the session. Stopping it, restarting the phone or Android killing the process requires a new login.

There is no device PIN. Anyone holding a linked Passport can operate it. All Lights Off includes every light exposed to this HA account. If a command times out, check the actual state before pressing again. A lost reply can follow a successful command.

## Source and builds

- `src/main` contains the application overlay. `patches/ai-passport-integration.patch` includes board integration and button timing. `scripts/install.sh` expects a **clean** checkout pinned to UPSTREAM. Keep your working board checkout separate.
- `companion` is the native Android app. `web/provision` is the initial configuration page. `preview.py` runs the desktop simulator. `connect.py` opens the interactive HA picker.
- Customize the room aliases in `rooms.py`, `firmware_rooms.py`, `overview.jinja` and `heat_pump.jinja`. Room groups and demo entities are examples. The default heat pump example is Main Zone. Use Python 3 with Jinja2. Run `python firmware_rooms.py` and `python generate_overview.py` from this directory after edits. Commit both generated headers and companion/rooms.json.
- Run `bash scripts/install.sh ../passport-board` against the clean pinned board tree. Activate ESP-IDF 5.5.3 in that tree and run `./tools/validate.sh`. Check the board's actual partition table separately before any installation. See [release notes](RELEASE.md).
- In `companion`, use Android SDK 36, JDK 17 or 21 and Gradle 8.13. Run `gradle assembleDebug`. The resulting debug APK is in build/outputs/apk/debug. Updates require the original signing key. Keep that key outside Git.

## Verification

Run `python test_templates.py`, `python test_heat.py` and the desktop test scripts from this directory. Desktop tests need Tk. The Windows native checks use Zig at ../pocket-tools/ziglang/zig.exe and the provider test uses cJSON at ../idf553/components/json/cJSON. Run check_host.py, test_native.py, test_overview_keys.py and test_ha_probe.py. For Android run these from companion.

```sh
javac -d build/test src/main/java/local/pocket/link/Wire.java test/WireTest.java
java -cp build/test local.pocket.link.WireTest
```

MIT license. Retain the original notices in LICENSE.
