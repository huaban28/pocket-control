# Pocket Control v1.2.0

Pocket Link 0.3 for Android 13 or later supports two Passports connected to one Home Assistant server. See [README](README.md) for provisioning, controls, builds and tests.

## Changes

- Remember tokens stores an encrypted pair in the phone's no-backup directory using an Android Keystore key. Tokens are tied to the server address. Stop the links to replace or delete them.
- Reopening an interrupted active session can reconnect automatically. After an intentional stop, tap Connect Passports to reconnect with saved credentials.
- Each Passport tries Wi-Fi after eight seconds of continuous Bluetooth disconnection. A faster reconnection cancels the restart. Initial pairing has no deadline. If the saved network is unavailable, the Passport can return to phone mode.
- Update both Passports for the new timeout behavior. Keep each device's own partition layout and HA settings.

## Verification and limitations

Both devices booted and refreshed their dashboards. Bluetooth delivery and recovery from a short dropout were observed. The eight-second fallback was tested with simulated timing. Host tests covered shared and separate credentials, server binding and key mismatch. The encrypted file was present on the phone. A full on-device credential restore and a sustained Bluetooth dropout were not independently verified. Physical deep-sleep wake and battery life remain unverified.

## Backup and recovery

Keep every device's original flash backup and checksum separately. Preserve the Android signing key outside Git. Never distribute private settings, firmware dumps or credentials.

Verify the exact board identity, backup checksum, partition table and app image before writing firmware. Factory slot sizes vary even across 8 MiB boards. The check_slot.py utility accepts only a 4 MiB factory slot at 0x10000. A 3 MiB layout requires a separate check against its own table. Do not bypass a failing check. Use an app-only image at the verified factory offset for compatible boards. Keep the existing bootloader, partition table, settings, identity and storage intact.

Apply custom settings to the current source in a private working copy. Older source overlays may replace the new Android interface. Migrate settings individually when updating from v1.0.0.
