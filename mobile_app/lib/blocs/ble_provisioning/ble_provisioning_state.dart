import 'package:equatable/equatable.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';

enum BleProvisioningStatus {
  idle,
  scanning,
  hubFound,
  connecting,
  connected,
  provisioning,
  provisionedSuccess,
  error,
}

class BleProvisioningState extends Equatable {
  final BleProvisioningStatus status;
  final List<ScanResult> discoveredDevices;
  final List<Map<String, dynamic>> wifiNetworks;
  final bool isScanningWifi;
  final BluetoothDevice? connectedDevice;
  final String? assignedIp;
  final String? ssid;
  final String? errorMessage;

  const BleProvisioningState({
    this.status = BleProvisioningStatus.idle,
    this.discoveredDevices = const [],
    this.wifiNetworks = const [],
    this.isScanningWifi = false,
    this.connectedDevice,
    this.assignedIp,
    this.ssid,
    this.errorMessage,
  });

  BleProvisioningState copyWith({
    BleProvisioningStatus? status,
    List<ScanResult>? discoveredDevices,
    List<Map<String, dynamic>>? wifiNetworks,
    bool? isScanningWifi,
    BluetoothDevice? connectedDevice,
    String? assignedIp,
    String? ssid,
    String? errorMessage,
  }) {
    return BleProvisioningState(
      status: status ?? this.status,
      discoveredDevices: discoveredDevices ?? this.discoveredDevices,
      wifiNetworks: wifiNetworks ?? this.wifiNetworks,
      isScanningWifi: isScanningWifi ?? this.isScanningWifi,
      connectedDevice: connectedDevice ?? this.connectedDevice,
      assignedIp: assignedIp ?? this.assignedIp,
      ssid: ssid ?? this.ssid,
      errorMessage: errorMessage ?? this.errorMessage,
    );
  }

  @override
  List<Object?> get props => [
        status,
        discoveredDevices,
        wifiNetworks,
        isScanningWifi,
        connectedDevice,
        assignedIp,
        ssid,
        errorMessage,
      ];
}
