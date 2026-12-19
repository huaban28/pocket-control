# Pocket Control v1.0.0

Source distribution for the ESP32-C3 AI Passport and Android. Build the firmware and companion from the same release. See README.md for setup and tests. The Android project requires API 33 or newer. Enter your own Home Assistant address and access token on your devices.

## Hardware compatibility

Check the partition table and backup of your own board before installation. The optional check_slot.py utility is specific to an 8 MiB ESP32-C3 with a 4 MiB factory slot at 0x10000. Other layouts need their own verification. Never flash an unverified merged image. Keep backups, configuration and signing keys outside the repository.

## Limitations

Background delivery requires an active Android service and a network route to Home Assistant. Long-running battery use and roaming have not been soak-tested. Verify equipment state after any interrupted operation.
