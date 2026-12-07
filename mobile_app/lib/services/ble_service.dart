import 'dart:async';
import 'dart:convert';
import 'dart:io';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import '../constants/ble_uuids.dart';

class BleService {
  BluetoothDevice? _connectedDevice;
  BluetoothCharacteristic? _charSsid;
  BluetoothCharacteristic? _charPass;
  BluetoothCharacteristic? _charWifiStatus;
  BluetoothCharacteristic? _charDeviceState;
  BluetoothCharacteristic? _charCommand;
  BluetoothCharacteristic? _charWifiScan;

  StreamSubscription<BluetoothConnectionState>? _connStateSub;

  BluetoothDevice? get connectedDevice => _connectedDevice;
  bool get isConnected => _connectedDevice != null && _connectedDevice!.isConnected;

  bool _matchesMarcoHub(ScanResult r) {
    final targetName = BleUuids.deviceName.toLowerCase();
    final targetUuid = BleUuids.serviceMarco.toLowerCase();
    final platformName = r.device.platformName.toLowerCase();
    final advName = r.advertisementData.advName.toLowerCase();
    final hasService = r.advertisementData.serviceUuids.any(
      (u) => u.toString().toLowerCase() == targetUuid || u.toString().toLowerCase() == 'fa00',
    );
    return platformName == targetName || advName == targetName || hasService;
  }

  Stream<List<ScanResult>> scanForHub({Duration timeout = const Duration(seconds: 12)}) async* {
    await FlutterBluePlus.adapterState
        .where((s) => s == BluetoothAdapterState.on)
        .first
        .timeout(const Duration(seconds: 6), onTimeout: () => BluetoothAdapterState.unknown);

    await FlutterBluePlus.stopScan();
    await FlutterBluePlus.startScan(timeout: timeout);

    yield* FlutterBluePlus.scanResults.map(
      (results) => results.where(_matchesMarcoHub).toList(),
    );
  }

  Future<void> stopScan() async {
    await FlutterBluePlus.stopScan();
  }

  Future<bool> connect(BluetoothDevice device) async {
    try {
      await device.connect(autoConnect: false, timeout: const Duration(seconds: 10));
      _connectedDevice = device;

      // Request large MTU on Android (iOS negotiates 517 MTU automatically with ESP32)
      if (Platform.isAndroid) {
        try {
          await device.requestMtu(512);
        } catch (_) {}
      }

      await _connStateSub?.cancel();
      _connStateSub = device.connectionState.listen((s) {
        if (s == BluetoothConnectionState.disconnected) {
          _connectedDevice = null;
        }
      });

      List<BluetoothService> services = await device.discoverServices();
      for (var s in services) {
        final su = s.uuid.toString().toLowerCase();
        if (su == BleUuids.serviceMarco.toLowerCase() || su == 'fa00') {
          for (var c in s.characteristics) {
            final u = c.uuid.toString().toLowerCase();
            if (u == BleUuids.charWifiSsid.toLowerCase() || u == 'fa01') _charSsid = c;
            if (u == BleUuids.charWifiPass.toLowerCase() || u == 'fa02') _charPass = c;
            if (u == BleUuids.charWifiStatus.toLowerCase() || u == 'fa03') _charWifiStatus = c;
            if (u == BleUuids.charDeviceState.toLowerCase() || u == 'fa04') _charDeviceState = c;
            if (u == BleUuids.charCommand.toLowerCase() || u == 'fa05') _charCommand = c;
            if (u == BleUuids.charWifiScan.toLowerCase() || u == 'fa06') _charWifiScan = c;
          }
        }
      }

      if (_charWifiStatus != null) {
        await _charWifiStatus!.setNotifyValue(true);
      }
      if (_charDeviceState != null) {
        await _charDeviceState!.setNotifyValue(true);
      }
      if (_charWifiScan != null) {
        await _charWifiScan!.setNotifyValue(true);
      }

      return true;
    } catch (e) {
      print("BLE Connect error: $e");
      await disconnect();
      return false;
    }
  }

  Future<void> disconnect() async {
    await _connStateSub?.cancel();
    _connStateSub = null;
    if (_connectedDevice != null) {
      try {
        await _connectedDevice!.disconnect();
      } catch (_) {}
      _connectedDevice = null;
    }
  }

  Future<String?> readDeviceState() async {
    if (_charDeviceState == null) return null;
    try {
      final bytes = await _charDeviceState!.read();
      if (bytes.isEmpty) return null;
      return utf8.decode(bytes);
    } catch (e) {
      print("BLE readDeviceState error: $e");
      return null;
    }
  }

  Future<void> requestWifiScan() async {
    await sendCommand(jsonEncode({'action': 'wifi_scan'}));
  }

  Stream<List<Map<String, dynamic>>> listenWifiScanResults() {
    if (_charWifiScan == null) return const Stream.empty();
    return _charWifiScan!.onValueReceived.map((bytes) {
      try {
        final decoded = jsonDecode(utf8.decode(bytes)) as Map<String, dynamic>;
        final list = decoded['networks'] as List<dynamic>? ?? [];
        return list.whereType<Map<String, dynamic>>().toList();
      } catch (e) {
        print("BLE Wi-Fi scan parse error: $e");
        return <Map<String, dynamic>>[];
      }
    });
  }

  Future<void> sendWifiCredentials(String ssid, String password) async {
    if (_charSsid != null) {
      await _charSsid!.write(utf8.encode(ssid), withoutResponse: false);
    }
    if (_charPass != null) {
      await _charPass!.write(utf8.encode(password), withoutResponse: false);
    }
  }

  Stream<Map<String, dynamic>> listenWifiStatus() {
    if (_charWifiStatus == null) return const Stream.empty();
    return _charWifiStatus!.onValueReceived.map((bytes) {
      try {
        String str = utf8.decode(bytes);
        return jsonDecode(str) as Map<String, dynamic>;
      } catch (e) {
        return <String, dynamic>{'raw': utf8.decode(bytes, allowMalformed: true)};
      }
    });
  }

  Stream<String> listenDeviceState() {
    if (_charDeviceState == null) return const Stream.empty();
    return _charDeviceState!.onValueReceived.map((bytes) => utf8.decode(bytes));
  }

  Future<bool> sendStateOverBle(String jsonPayload) async {
    if (_charDeviceState == null || !isConnected) return false;
    try {
      // Use write-with-response for guaranteed delivery of full JSON with 517 MTU
      await _charDeviceState!.write(utf8.encode(jsonPayload), withoutResponse: false);
      return true;
    } catch (e) {
      try {
        await _charDeviceState!.write(utf8.encode(jsonPayload), withoutResponse: true);
        return true;
      } catch (e2) {
        print("Error writing state over BLE: $e2");
        return false;
      }
    }
  }

  Future<void> sendCommand(String commandJson) async {
    if (_charCommand != null && isConnected) {
      await _charCommand!.write(utf8.encode(commandJson), withoutResponse: false);
    }
  }
}
