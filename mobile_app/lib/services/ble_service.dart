import 'dart:async';
import 'dart:convert';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import '../constants/ble_uuids.dart';

class BleService {
  BluetoothDevice? _connectedDevice;
  BluetoothCharacteristic? _charSsid;
  BluetoothCharacteristic? _charPass;
  BluetoothCharacteristic? _charWifiStatus;
  BluetoothCharacteristic? _charDeviceState;
  BluetoothCharacteristic? _charCommand;

  StreamSubscription? _statusSubscription;
  StreamSubscription? _stateSubscription;

  BluetoothDevice? get connectedDevice => _connectedDevice;
  bool get isConnected => _connectedDevice != null;

  // Scan for Marco Hub
  Stream<List<ScanResult>> scanForHub({Duration timeout = const Duration(seconds: 10)}) {
    FlutterBluePlus.startScan(
      withNames: [BleUuids.deviceName],
      timeout: timeout,
    );
    return FlutterBluePlus.scanResults;
  }

  Future<void> stopScan() async {
    await FlutterBluePlus.stopScan();
  }

  // Connect to Marco Hub & discover GATT characteristics
  Future<bool> connect(BluetoothDevice device) async {
    try {
      await device.connect(autoConnect: false, timeout: const Duration(seconds: 8));
      _connectedDevice = device;

      // Discover services
      List<BluetoothService> services = await device.discoverServices();
      for (var s in services) {
        if (s.uuid.toString().toLowerCase() == BleUuids.serviceMarco.toLowerCase()) {
          for (var c in s.characteristics) {
            String u = c.uuid.toString().toLowerCase();
            if (u == BleUuids.charWifiSsid.toLowerCase()) _charSsid = c;
            if (u == BleUuids.charWifiPass.toLowerCase()) _charPass = c;
            if (u == BleUuids.charWifiStatus.toLowerCase()) _charWifiStatus = c;
            if (u == BleUuids.charDeviceState.toLowerCase()) _charDeviceState = c;
            if (u == BleUuids.charCommand.toLowerCase()) _charCommand = c;
          }
        }
      }

      // Enable notifications
      if (_charWifiStatus != null) {
        await _charWifiStatus!.setNotifyValue(true);
      }
      if (_charDeviceState != null) {
        await _charDeviceState!.setNotifyValue(true);
      }

      return true;
    } catch (e) {
      print("BLE Connect error: $e");
      await disconnect();
      return false;
    }
  }

  Future<void> disconnect() async {
    _statusSubscription?.cancel();
    _stateSubscription?.cancel();
    if (_connectedDevice != null) {
      await _connectedDevice!.disconnect();
      _connectedDevice = null;
    }
  }

  // Send Wi-Fi credentials
  Future<void> sendWifiCredentials(String ssid, String password) async {
    if (_charSsid != null) {
      await _charSsid!.write(utf8.encode(ssid), withoutResponse: false);
    }
    if (_charPass != null) {
      await _charPass!.write(utf8.encode(password), withoutResponse: false);
    }
  }

  // Stream Wi-Fi pairing responses from Hub
  Stream<Map<String, dynamic>> listenWifiStatus() {
    if (_charWifiStatus == null) return const Stream.empty();
    return _charWifiStatus!.onValueReceived.map((bytes) {
      try {
        String str = utf8.decode(bytes);
        return jsonDecode(str) as Map<String, dynamic>;
      } catch (e) {
        return <String, dynamic>{'raw': utf8.decode(bytes)};
      }
    });
  }

  // Stream Device State updates from Hub over BLE
  Stream<String> listenDeviceState() {
    if (_charDeviceState == null) return const Stream.empty();
    return _charDeviceState!.onValueReceived.map((bytes) => utf8.decode(bytes));
  }

  // Send real-time state control over BLE (fallback when Wi-Fi is offline)
  Future<bool> sendStateOverBle(String jsonPayload) async {
    if (_charDeviceState == null) return false;
    try {
      await _charDeviceState!.write(utf8.encode(jsonPayload), withoutResponse: true);
      return true;
    } catch (e) {
      print("Error writing state over BLE: $e");
      return false;
    }
  }

  // Send command (e.g. factory reset)
  Future<void> sendCommand(String commandJson) async {
    if (_charCommand != null) {
      await _charCommand!.write(utf8.encode(commandJson), withoutResponse: false);
    }
  }
}
