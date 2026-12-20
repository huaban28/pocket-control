# Pocket Control v1.1.0

This release pairs the ESP32-C3 dashboard with Pocket Link 0.2 for Android 13 or later. See [README](README.md) for provisioning, controls, builds and tests.

## Changes

- One phone can maintain two Bluetooth links to the same Home Assistant server. Each Passport may have its own token. Names, pause, resume and reconnection work independently.
- Battery mode dims to 10% after 30 seconds, switches off the backlight after 2 minutes and requests deep sleep after 15 minutes. Tap UP to wake. A USB data host or the manual stay-awake option keeps the dashboard visible.
- When upgrading an existing ESP-IDF build directory, check that CONFIG_HA_DIM_BRIGHTNESS is 10 and CONFIG_HA_DIM_AFTER_SECONDS is 30. Saved sdkconfig values can override new defaults.

## Verification and limitations

The deployed builds delivered both dashboards simultaneously and returned room data over Bluetooth. Automatic reconnection and USB stay-awake were observed. Host tests cover timer transitions, command handling, token isolation, connection order, stale callbacks and retries. Physical deep-sleep wake on battery, battery life and extended roaming remain unverified. Control tests used mocks.

## Backup and recovery

Keep every device's original flash backup and checksum separately. Preserve the Android signing key outside Git. Never distribute private settings, firmware dumps or credentials.

Verify the exact board identity, backup checksum, partition table and app image before writing firmware. Factory slot sizes vary even across 8 MiB boards. The check_slot.py utility accepts only a 4 MiB factory slot at 0x10000. A 3 MiB layout requires a separate check against its own table. Do not bypass a failing check. Use an app-only image at the verified factory offset for compatible boards. Keep the existing bootloader, partition table, settings, identity and storage intact.

Apply custom settings to the current source in a private working copy. Older source overlays may replace the new Android interface. Migrate settings individually when updating from v1.0.0.
