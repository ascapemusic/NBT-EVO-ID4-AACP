# Coding for the car

From [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto), for **iDrive 6**. On iDrive 4 it is not known yet which of these are needed. Look here only if the
phone's Android Auto link keeps being refused, which the log then says.

The values can be set with BimmerCode, BimmerUtility, E-Sys, ProTool or another coding app. Write down the old values first.

| Unit | Function | Value | For |
|---|---|---|---|
| 3000 HMI | `REMOTE_HMI`, `A4A`, `A4A_REMOTE_APS` | `AKTIV` | Menu entry |
| 3002 AUDIO_TUNER_TRAFFIC | `A4A_ANDROID` | `AKTIV` | Bluetooth, "ServiceRequestError" |
| 3003 TELEFON_TELEMATIK_ONLINE | `A4A_WIRELESS_ANDROID` | `AKTIV` | Bluetooth, "ServiceRequestError" |
| 3000 HMI | `ENT_MIRACAST`, `ENT_MC_WLAN_STREAM_DMP`, `ENT_MIRACAST_DISPLAY_SETTINGS`, `WLAN_WIFI_DIRECT`, `WLAN_STATUS`, `WLAN_AP` | `AKTIV` | Wi-Fi |

After that, on iDrive 6: Manage Mobile Devices > Settings, and tick Vehicle WiFi.
