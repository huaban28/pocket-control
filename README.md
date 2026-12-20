# Pocket Control

**A pocket Home Assistant remote for the FoloToy AI Passport (ESP32-C3), with an optional Android companion, Pocket Link.**

Pocket Control turns the AI Passport's small display and three physical buttons (Up / OK / Down) into a glanceable, room-by-room Home Assistant controller. Walk around the house and check lights, temperature, water flow, EV charging, and who is home — or toggle a light — without unlocking a phone or opening the Home Assistant app.

It works two ways:

- **Wi-Fi mode** — the Passport talks directly to Home Assistant on your local network.
- **Phone mode (Pocket Link)** — when Wi-Fi is unavailable (or you are away from home), the Passport talks over Bluetooth LE to an Android phone, and the phone relays requests to Home Assistant through your Tailscale VPN.

> **Status:** v1.2.0, source release. New in v1.2.0: encrypted token storage, automatic reconnection, and eight-second Bluetooth-to-Wi-Fi fallback in Pocket Link 0.3 (v1.1.0 added battery-saving mode and two independent Passport links). This repository contains the application overlay, the Android companion, templates, and tests — no prebuilt firmware or APK. You build both from source (see [Build from source](#build-from-source)). Build the firmware and companion from the same release so their Bluetooth protocol matches.

Pocket Control is based on the [AI Passport Home Assistant dashboard](https://github.com/anneviliu/ai-passport-home-assistant) and the official [FoloToy AI Passport](https://github.com/folotoy/ai-passport) board project at the pinned revision in [UPSTREAM](UPSTREAM). The [original setup guide](UPSTREAM-README.md) covers browser provisioning and attribution; the dashboard behavior described here supersedes its dashboard instructions.

## Screenshots

<p align="center">
  <img src="docs/images/overview.svg?v=3" width="300" height="363" alt="Pocket Control home overview on the AI Passport: 1 light on, 70.0 °F outside, 0 gal/min water flow, EV not connected">
  <br>
  <em>Home overview — lights, outside temperature, water flow, and EV status at a glance. Hold OK to turn off all lights.</em>
</p>

| Room groups | Room controls |
| --- | --- |
| <p align="center"><img src="docs/images/rooms.svg?v=3" width="300" height="363" alt="Room and system group list showing Lights on, People and phones, 3D Printer, and Water / Flume"></p> | <p align="center"><img src="docs/images/living-dining.svg?v=3" width="300" height="363" alt="Living and Dining group listing four lights with their on/off states"></p> |
| 21 room and system groups, classified automatically by entity name. | Toggle individual lights with OK; hold UP to go back. |

| Heat pump | 3D printer |
| --- | --- |
| <p align="center"><img src="docs/images/heat-pump.svg?v=3" width="300" height="363" alt="Heat Pump page showing heat_cool idle mode, 50–85 °F target range, 65.0 °F inside, and 70.0 °F outside"></p> | <p align="center"><img src="docs/images/3d-printer.svg?v=3" width="300" height="363" alt="3D Printer group listing printer job and axis entities"></p> |
| Mode/activity, target range, and inside/outside temperatures. | Any Home Assistant entities — here a 3D printer — land in their own group. |

## Highlights

- **Four-card home overview** — lights on, outside (or inside) temperature, water flow (or people home), and EV charger status (or inside temperature), computed live by Home Assistant templates.
- **21 room and system groups** — browse lights, switches, sensors, climate, media players, locks, covers, fans, and more, automatically classified by entity name. No per-entity configuration list to maintain.
- **Real controls, not just readings** — toggle lights and switches from the device; a guarded gesture turns off **all** lights in the house.
- **Heat-pump readings page** — mode/activity, target temperature or range, inside/outside temperature, and related sensors for a climate zone.
- **Works away from home Wi-Fi** — Pocket Link relays over Bluetooth + Tailscale, and is also the automatic fallback when Wi-Fi fails at startup.
- **Remembered, encrypted** — optional token storage encrypted with an Android Keystore key in the app's no-backup directory, bound to the server address; interrupted sessions reconnect automatically, and a Passport whose Bluetooth link stays down for eight seconds falls back to its saved Wi-Fi network.
- **Two Passports, one phone** — Pocket Link maintains two independent Bluetooth links to the same Home Assistant server, each Passport with its own token (or a shared one), custom name, and pause/resume/reconnect.
- **Battery mode** — dims to 10% after 30 seconds, backlight off at 2 minutes, deep sleep at 15 minutes; tap Up to wake. A USB data host or manual stay-awake keeps it visible.
- **Desktop simulator** — preview and click through the dashboard on your computer, with demo data or against your live Home Assistant, before flashing anything.
- **No cloud account** — provisioning happens in the browser over encrypted Bluetooth; the device and phone talk only to *your* Home Assistant.

## How it works

```text
Wi-Fi mode
  AI Passport ── Wi-Fi (2.4 GHz) ──▶ Home Assistant REST + template API

Phone mode
  AI Passport ── Bluetooth LE ──▶ Android phone (Pocket Link)
                                      │  Tailscale VPN
                                      ▼
                                  Home Assistant template API
```

The room lists and overview cards are not hard-coded entity lists. The firmware and companion send Home Assistant [Jinja templates](https://www.home-assistant.io/docs/configuration/templating/) to the `/api/template` endpoint; Home Assistant evaluates them against its current states and returns a small, bounded result (four rows at a time) that fits the Passport's display and memory. Classification is by keyword matching on entity IDs and friendly names — for example, anything with `kitchen` in its name lands in **Kitchen & Media Room**. Rename an entity in Home Assistant and it moves groups on the next refresh; nothing on the device changes.

Bluetooth frames between the Passport and Pocket Link are sealed with a key derived from your Home Assistant token, which is why the phone must be given the **same** token as the Passport (see [Pocket Link](#pocket-link-android-companion)).

## Requirements

| Piece | Requirement |
| --- | --- |
| Device | FoloToy AI Passport (ESP32-C3), flashed with firmware built from this repo |
| Home Assistant | A reachable instance (local URL or HTTPS) and a **long-lived access token** (Home Assistant → your profile → Security → Long-lived access tokens) |
| Wi-Fi | 2.4 GHz network that can reach Home Assistant (ESP32-C3 has no 5 GHz radio) |
| Provisioning | Current desktop or Android Chrome/Edge (Web Bluetooth over HTTPS; iPhone/iPad Safari cannot provision) |
| Pocket Link (optional) | Android 13+ phone, Bluetooth on, Tailscale connected and routing to your Home Assistant host |
| Building | ESP-IDF 5.5.3 for firmware; Android SDK 36 + JDK 17/21 + Gradle 8.13 for the companion; Python 3 with Jinja2 for templates/simulator |

## Quick start

### 1. Build and flash the firmware

Follow [Build from source](#build-from-source) below. Check your board's actual partition table and keep a backup of the original firmware before installing anything (see [RELEASE.md](RELEASE.md)). Never flash an unverified merged image, and do not erase the whole device — the official project keeps device identity and a permanent Recovery path on it.

### 2. Provision the Passport

Open the provisioning page from the [original setup guide](UPSTREAM-README.md) in desktop/Android Chrome or Edge and connect to the device over Bluetooth. You will enter:

- your 2.4 GHz Wi-Fi network and password,
- your Home Assistant base URL (for example `http://homeassistant.local:8123` on a trusted LAN, or an HTTPS address),
- a long-lived Home Assistant access token — treat it like a password; a device-specific token you can revoke is best,
- up to four entity IDs (see the next step — this choice selects the dashboard mode).

### 3. Choose a dashboard mode

The first entity slot selects the mode:

- **Room dashboard (recommended):** put exactly `sun.sun` in the first entity slot and leave the other three empty. (`sun.sun` is just a mode marker — the overview and rooms are then built from templates over all your entities.)
- **Favorites mode:** put one to four real entity IDs in the slots, for example:

  ```text
  light.desk
  switch.coffee_maker
  sensor.living_room_temperature
  binary_sensor.front_door
  ```

  Each becomes a card; lights and switches can be toggled, other domains are read-only. This is the original upstream dashboard behavior.

### 4. Use it

See [Daily use](#daily-use). Optionally set up [Pocket Link](#pocket-link-android-companion) for use away from home Wi-Fi.

## Daily use

The room dashboard opens on the four-card overview. A typical overview looks like:

| Card | Example | Meaning |
| --- | --- | --- |
| Lights | `3 on` | Number of lights currently on |
| Outside | `51 °F` | Outdoor temperature (falls back to inside temperature) |
| Water | `0.3 gal/min` | Current water flow if a Flume-style flow sensor is found; otherwise `Home · 2 people` |
| EV | `Disconnected` | EV charger status/power if found; otherwise inside temperature |

Flume flow is shown, but leak and high-flow warning flags are filtered out **on this display only** — your Home Assistant alerts and automations are unaffected.

### Buttons

| Gesture on the room dashboard | Result |
| --- | --- |
| Tap Up or Down | Select a card or row |
| Tap OK on a card | Wi-Fi mode: open details. Bluetooth mode: expand or collapse the card |
| Hold Up | Open the room groups, or go back one level |
| Tap OK inside rooms | Open a group, toggle the selected light/switch immediately, or refresh a sensor |
| Hold OK on Lights, then press OK | Turn off **all** Home Assistant lights. Either arrow cancels |
| Hold OK on the second card | Toggle stay-awake for this session (overrides battery sleep) |
| Hold OK on the fourth card | Restart into phone mode, or return to Wi-Fi mode |
| Hold Down on the dashboard | Request setup (provisioning) on restart |

### Battery mode

The dashboard dims to 10% after 30 seconds of inactivity, turns the backlight off at 2 minutes, and enters deep sleep at 15 minutes. A dark screen consumes the first button gesture, so an accidental toggle cannot happen from a dim screen. Tap **Up** to wake from deep sleep; the device reboots and reconnects in its previous mode (avoid holding Up during boot). An active USB data host keeps the screen bright — charge-only cables and wall adapters can look like battery power. Hold OK on the second card to toggle stay-awake until the next restart; if already asleep, tap Up first.

When upgrading an existing ESP-IDF build directory, check that `CONFIG_HA_DIM_BRIGHTNESS` is 10 and `CONFIG_HA_DIM_AFTER_SECONDS` is 30 — saved `sdkconfig` values can override the new defaults.

### Room and system groups

Hold Up to browse 21 groups. Entities are classified automatically by domain and by keywords in the entity ID / friendly name:

`Lights on` · `People & phones` · `3D Printer` · `Water / Flume` · `Garage / EV` · `Heat Pump` · `PC` · `Media` · `Family Room` · `Living & Dining` · `Kitchen & Media Room` · `Master Suite` · `Hallway & Entry` · `Bedrooms` · `Office` · `Front Porch` · `NAS` · `Weather` · `All lights` · `Switches` · `Sensors`

Examples of how naming drives classification:

| Entity | Lands in | Why |
| --- | --- | --- |
| `light.kitchen_main` ("Kitchen Main") | Kitchen & Media Room | name contains `kitchen` |
| `light.master_bedroom` | Master Suite | `master` wins over the generic `bedroom` rule |
| `sensor.flume_current_flow` | Water / Flume | `flume` |
| `switch.office_fan` | Office | `office` |
| `person.resident` | People & phones | `person` domain |
| `climate.main_zone` | Heat Pump | `climate` domain |
| `sensor.attic_temperature` | Other / Sensors | no keyword matches |

Supported domains: `sensor`, `binary_sensor`, `switch`, `light`, `person`, `device_tracker`, `climate`, `media_player`, `number`, `humidifier`, `weather`, `fan`, `cover`, `lock`. Groups with no matching entities simply don't appear. The **Heat Pump** group is a readings page (mode, target, inside/outside, related sensors) rather than a thermostat control.

## Pocket Link (Android companion)

Pocket Link lets the Passport work wherever your phone has Tailscale connectivity — a hotel, the office, or just a dead Wi-Fi corner at home. Phone mode is also the fallback when Wi-Fi fails at startup.

1. Connect your Android phone to Tailscale, enable Bluetooth, and verify Home Assistant works from the phone.
2. Open Pocket Link and enter the destination: either a trusted HTTPS origin (for example `https://ha.example.net`) or your Home Assistant host's Tailscale IPv4 address with no port (for example `100.101.102.103`). The IP form uses HTTP port 8123 *through the VPN*. The app checks that a VPN is active but cannot verify which provider it is — confirm the destination is actually routed by Tailscale.
3. Enter the **same** long-lived Home Assistant token used by the first Passport. (Bluetooth frames are sealed with a token-derived key, so a different token will not pair.) For a second Passport, enter its token if it differs, or leave the second field blank to reuse the first. Both devices use one Home Assistant server. Grant Nearby devices access, allow notifications so the foreground service stays visible, and tap **Connect Passports**. With **Remember tokens** enabled, tokens are encrypted using an Android Keystore key and stored in the app's no-backup directory, bound to the server address; without it, tokens stay in memory for the session only. The app excludes itself from Android backup either way.
4. On each Passport, hold OK on the fourth card to enter phone mode. Once linked, hold Up for the room groups, exactly as in Wi-Fi mode.
5. The foreground service keeps running when the app is minimized and retries after a disconnect. Pause and Resume work independently per Passport; **Stop all links** ends the session. When saved tokens are available, tap **Connect Passports** to restart without typing them again; reopening the app after an interrupted active session resumes it automatically, while an intentional stop is respected.

### Bluetooth disconnects

After an established Bluetooth link has been disconnected for eight seconds, that Passport restarts and tries its saved Wi-Fi network; an earlier reconnection cancels the restart. This includes Pause, Stop all links, and loss of radio contact — initial phone pairing does not time out. If Wi-Fi is unavailable at startup, the device returns to waiting for Bluetooth; Wi-Fi without a responsive Home Assistant server can still report an HA error. Hold OK on the fourth dashboard card to re-enter phone mode. Update both Passports for the new timeout behavior, keeping each device's own partition layout and HA settings.

### Two Passports

Provision each Passport separately before connecting. For initial naming, put one in phone mode, wait for its status to show a delivered dashboard, then choose Rename; repeat with the second. With separate tokens the app can match each device even if the second connects first; with a shared token, the first device discovered gets the first available slot. The app keeps the Home Assistant address, device identifiers, and names in app-private preferences. With Remember tokens enabled, the encrypted token record is bound to the server address — anyone with access to the unlocked phone can start the link. After stopping, leave fields blank to reuse saved values, enter replacements to change them, or tap **Delete saved tokens**; to switch servers, delete the old tokens first. Without Remember tokens, stopping ends access until the tokens are entered again. Stop all links to forget an individual assignment. A single filtered Bluetooth scanner manages both devices, and both dashboards can be delivered simultaneously.

### Safety notes

- There is **no device PIN**. Anyone holding a linked Passport can operate it, including All Lights Off, which covers every light exposed to that Home Assistant account. Use a dedicated HA user/token if you want to limit what the device can reach.
- If a command times out, check the actual state before pressing again — a lost reply can follow a successful command, and a second press would toggle it back.
- Keep the token private. If it ever appears in a chat, screenshot, or log, revoke it in Home Assistant and provision a new one.

## Try it on your desktop first

`preview.py` is a Tk simulator of the dashboard — handy for seeing the layout and classification before flashing:

```sh
python preview.py            # demo data, no Home Assistant needed
```

Demo mode includes sample lights, a printer, water flow, an EV charger, and a heat pump, so the overview and room groups are populated. Mouse clicks work, as do arrow keys, Enter, `H` (rooms/back), `R` (refresh), and `S` (setup).

Against your live Home Assistant (HTTPS only, token prompted with hidden input):

```sh
python preview.py --live https://ha.example.net light.desk sensor.room_temp
```

`connect.py` goes further: it logs in (token kept in memory only), lists your light/switch/sensor/binary_sensor/climate entities, and lets you search and pick favorites or auto-pick them by section, then opens the simulator with the room overview:

```sh
python connect.py
```

## Customize for your home

The shipped keywords and templates are examples tuned to one house; expect to adjust them. The pieces:

| File | What to edit |
| --- | --- |
| `rooms.py` | `RULES` — group names and the keywords that classify entities into them (used by the simulator) |
| `firmware_rooms.py` | Generates the firmware/companion room queries from `RULES`, plus NAS/Weather/All-lights/Switches/Sensors groups |
| `overview.jinja` | The four overview cards: which sensors count as outside temperature, water flow, EV status, etc. |
| `heat_pump.jinja` | The heat-pump readings page; the example zone is "Main Zone" |

Example — add a nursery group and a keyword:

```python
# rooms.py
RULES = {
    "Nursery": ("nursery", "baby room"),
    # ... existing rules; earlier rules win, so order matters
}
```

After editing, regenerate the derived files and commit them together with your change:

```sh
python firmware_rooms.py    # writes src/main/room_queries.h and companion/rooms.json
python generate_overview.py  # writes src/main/overview.h (and self-tests the template)
```

Then rebuild the firmware and companion from the same tree. Note the overview template looks for sensors whose names contain phrases like `outdoor temperature`, `flume … flow`, or `ev charger` / `emporia`; if your sensors are named differently, either rename them in Home Assistant or adjust `overview.jinja`.

## Build from source

### Firmware

`src/main` is an application overlay on the official board project; `patches/ai-passport-integration.patch` carries the board integration and button timing. `scripts/install.sh` expects a **clean** checkout pinned to [UPSTREAM](UPSTREAM) and refuses a different commit or a dirty tree — keep your working board checkout separate.

```sh
git clone https://github.com/folotoy/ai-passport.git
git -C ai-passport checkout aa5678cb25a1d02c75dbf5f64da77b104c17b79b

git clone https://github.com/huaban28/pocket-control.git
./pocket-control/scripts/install.sh ./ai-passport

cd ai-passport
# Activate ESP-IDF 5.5.3 in this shell first.
./tools/validate.sh
```

Check the board's actual partition table separately before any installation, and read [RELEASE.md](RELEASE.md) — including the optional `check_slot.py`, which is specific to an 8 MiB ESP32-C3 with a 4 MiB factory slot at `0x10000`; other layouts need their own verification. Keep backups, configuration, and signing keys outside Git. Never commit a generated `sdkconfig` — it can contain your Wi-Fi password and Home Assistant token.

### Android companion

In `companion`, use Android SDK 36, JDK 17 or 21, and Gradle 8.13:

```sh
cd companion
gradle assembleDebug
# APK: build/outputs/apk/debug/
```

The companion requires Android API 33+. Updates must be signed with the original signing key, so keep that key safe and outside Git.

### Repository layout

| Path | Purpose |
| --- | --- |
| `src/main/` | Firmware application overlay: dashboard, rooms, provisioning, captive portal, UI/theme, fonts, screenshot protocol |
| `patches/` | Integration patch applied to the pinned upstream board tree |
| `companion/` | Pocket Link Android app (native Java, no third-party dependencies) |
| `web/provision/` | Browser provisioning page source |
| `rooms.py`, `firmware_rooms.py` | Room classification rules and query generation |
| `overview.jinja`, `heat_pump.jinja` | Home Assistant templates for the overview cards and heat-pump page |
| `preview.py`, `connect.py`, `picker.py`, `screens.py`, `sections.py` | Desktop simulator and entity picker |
| `tests/`, `test_*.py`, `companion/test/` | Host-side C, Python, and Java tests |
| `scripts/install.sh` | Installs the overlay into a clean pinned upstream checkout |
| `UPSTREAM`, `UPSTREAM-README.md` | Pinned upstream revision and the original setup guide |
| `RELEASE.md` | Release notes, hardware compatibility, limitations |

## Verification

Python tests (from the repository root; desktop/UI tests need Tk, templates need Jinja2):

```sh
python test_templates.py
python test_heat.py
python test_rooms.py
python test_sections.py
python test_picker.py
python test_screens.py
python test_preview.py
python test_power.py
python test_link_timeout.py
```

Native/host checks: `check_host.py` compiles and runs the C tests in `tests/`; `test_native.py`, `test_overview_keys.py`, `test_power.py`, and `test_link_timeout.py` host-test the device key handler, overview logic, battery timer/sleep worker, and Bluetooth-to-Wi-Fi fallback timing; `test_ha_probe.py` tests the Home Assistant provider preflight. The Windows-oriented scripts expect Zig at `../pocket-tools/ziglang/zig.exe`, and the provider test expects cJSON at `../idf553/components/json/cJSON` — adjust paths for your machine.

Android wire-protocol and two-device routing tests (from `companion`):

```sh
javac -d build/test src/main/java/local/pocket/link/Wire.java src/main/java/local/pocket/link/Links.java src/main/java/local/pocket/link/SavedPair.java test/WireTest.java test/LinksTest.java test/SavedPairTest.java
java -cp build/test local.pocket.link.WireTest
java -cp build/test local.pocket.link.LinksTest
java -cp build/test local.pocket.link.SavedPairTest
```

## Troubleshooting

| Symptom | Likely cause / fix |
| --- | --- |
| Dashboard shows four favorite cards instead of rooms | First entity slot isn't exactly `sun.sun`, or the other slots aren't empty. Re-provision. |
| A room group is missing | No entities matched its keywords. Check entity names against `RULES` in `rooms.py`, or rename entities in Home Assistant. |
| Overview card shows the fallback (e.g. people instead of water) | No sensor name matched the template's phrases. Rename the sensor or edit `overview.jinja` and regenerate. |
| Pocket Link won't pair | Token differs from the Passport's, Bluetooth/Nearby-devices permission denied, or the Passport isn't in phone mode (hold OK on card four). |
| Pocket Link connects but data fails | Tailscale not routing to the HA host, wrong IP/HTTPS origin, or revoked token. Verify Home Assistant loads from the phone first. |
| Provisioning page can't see the device | Use desktop/Android Chrome or Edge over HTTPS; iOS Safari has no Web Bluetooth. Hold Down on the dashboard to request setup on restart. |
| Hotel/office Wi-Fi blocks the device | Captive-portal guidance is built in; if the network still blocks it, use Pocket Link over Tailscale instead. |
| A toggle seems to do nothing, then flips twice | The first command succeeded but its reply was lost. Check actual state before pressing again. |

## Privacy and security

- Provisioning data travels directly from the browser to the nearby device over an encrypted Bluetooth session; there is no credential backend, and the page does not retain your Wi-Fi password or token in web storage.
- Saved device settings are **not** protected by encrypted local storage: physical access to the Passport should be treated as access to its Wi-Fi password and Home Assistant token. Use a dedicated, revocable token, ideally for a limited HA user.
- Pocket Link opts out of Android backup. Without Remember tokens, tokens stay in memory for the session only; with it, they are stored encrypted (Android Keystore key) in the no-backup directory, bound to the server address — anyone with the unlocked phone can start the link, so use Delete saved tokens before handing the phone over. The Home Assistant address, device identifiers, and custom names live in app-private preferences.
- HTTP to Home Assistant sends the token unencrypted; the companion only allows plain HTTP to a Tailscale-range IP (inside the VPN) and otherwise requires HTTPS. On the device, prefer HTTPS or a trusted LAN.
- Classification and templates run against your own Home Assistant; nothing is sent to a third-party cloud.

## Limitations

- Source-only release: no prebuilt firmware/APK, and flashing is at your own risk — verify your partition table and keep a backup.
- Background delivery in phone mode requires the Android foreground service and a live network route to Home Assistant. Both dashboards delivering simultaneously, automatic reconnection, Bluetooth recovery from a short dropout, and USB stay-awake were observed on real hardware; the eight-second fallback was tested with simulated timing, and a full on-device credential restore, a sustained Bluetooth dropout, physical deep-sleep wake on battery, battery life, and extended roaming remain unverified.
- The heat-pump page is readings-only; there is no thermostat control from the device.
- Keyword classification is heuristic — unusual entity names may land in the wrong group until renamed or the rules are adjusted.
- Verify equipment state after any interrupted operation.

## Upstream and license

Built on the [AI Passport Home Assistant dashboard](https://github.com/anneviliu/ai-passport-home-assistant) and the official [FoloToy AI Passport](https://github.com/folotoy/ai-passport) project at the commit recorded in [UPSTREAM](UPSTREAM). MIT license — retain the original notices in [LICENSE](LICENSE). The bundled Source Han Sans subset retains its included Open Font License notice in `src/main/fonts/`.
