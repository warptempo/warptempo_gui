package com.warptempo.gui;

import android.media.AudioDeviceInfo;
import android.media.AudioManager;
import java.nio.charset.StandardCharsets;

/**
 * WHAT AN AUDIO OUTPUT IS (architect 2026-12-29: "I'm only interested in
 * Bluetooth devices"; the rule is src/gui/playback.h's THE OUTPUT AND ITS
 * TRIM): the answer to MainActivity.audioOutput, and THE ONE TABLE OF
 * ANDROID'S BLUETOOTH OUTPUT TYPES (bluetoothName, below). It reads the
 * platform's own list of outputs (AudioManager.getDevices), which asks no
 * permission, and hands the address on EXACTLY AS IT COMES: masked, for an
 * app without the Bluetooth permission, which this one never asks. What the
 * address means is the native side's (device_config.h's THE OUTPUT'S KEY).
 */
final class AudioOutputs {
    private AudioOutputs() {}

    /**
     * THE BYTES: empty where the platform lists no output of that id;
     * otherwise one byte, 1 for a Bluetooth output and 0 for any other, then
     * UTF-8 text, the type's name, a line feed, and the address (empty where
     * the output has none).
     */
    static byte[] describe(AudioManager audio, int deviceId) {
        if (audio == null) return new byte[0];
        for (AudioDeviceInfo device
                : audio.getDevices(AudioManager.GET_DEVICES_OUTPUTS)) {
            if (device.getId() != deviceId) continue;
            final String bluetooth = bluetoothName(device.getType());
            final String name = bluetooth != null
                    ? bluetooth : otherName(device.getType());
            final byte[] text = (name + "\n" + device.getAddress())
                    .getBytes(StandardCharsets.UTF_8);
            final byte[] out = new byte[1 + text.length];
            out[0] = (byte) (bluetooth != null ? 1 : 0);
            System.arraycopy(text, 0, out, 1, text.length);
            return out;
        }
        return new byte[0];
    }

    // ANDROID'S BLUETOOTH OUTPUT TYPES, every one AudioDeviceInfo names at
    // the API level this app is compiled against, by the constant's own name;
    // null for every other type. (The constants are compiled in, so the ones
    // newer than the build's floor cost an older system nothing.)
    private static String bluetoothName(int type) {
        switch (type) {
            case AudioDeviceInfo.TYPE_BLUETOOTH_A2DP: return "BLUETOOTH_A2DP";
            case AudioDeviceInfo.TYPE_BLUETOOTH_SCO:  return "BLUETOOTH_SCO";
            case AudioDeviceInfo.TYPE_BLE_HEADSET:    return "BLE_HEADSET";
            case AudioDeviceInfo.TYPE_BLE_SPEAKER:    return "BLE_SPEAKER";
            case AudioDeviceInfo.TYPE_BLE_BROADCAST:  return "BLE_BROADCAST";
            case AudioDeviceInfo.TYPE_HEARING_AID:    return "HEARING_AID";
            default:                                  return null;
        }
    }

    // THE OTHER OUTPUTS' NAMES, for the open's log line alone: the ones this
    // tablet can have; any other says its number.
    private static String otherName(int type) {
        switch (type) {
            case AudioDeviceInfo.TYPE_BUILTIN_SPEAKER:  return "BUILTIN_SPEAKER";
            case AudioDeviceInfo.TYPE_WIRED_HEADSET:    return "WIRED_HEADSET";
            case AudioDeviceInfo.TYPE_WIRED_HEADPHONES: return "WIRED_HEADPHONES";
            case AudioDeviceInfo.TYPE_USB_DEVICE:       return "USB_DEVICE";
            case AudioDeviceInfo.TYPE_USB_HEADSET:      return "USB_HEADSET";
            case AudioDeviceInfo.TYPE_HDMI:             return "HDMI";
            default:                                    return "type " + type;
        }
    }
}
