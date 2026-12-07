import 'package:equatable/equatable.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';

abstract class BleProvisioningEvent extends Equatable {
  const BleProvisioningEvent();

  @override
  List<Object?> get props => [];
}

class StartBleScanEvent extends BleProvisioningEvent {}

class StopBleScanEvent extends BleProvisioningEvent {}

class ConnectToHubEvent extends BleProvisioningEvent {
  final BluetoothDevice device;
  const ConnectToHubEvent(this.device);

  @override
  List<Object?> get props => [device];
}

class RequestWifiNetworksScanEvent extends BleProvisioningEvent {
  final String? httpIpFallback;
  const RequestWifiNetworksScanEvent({this.httpIpFallback});

  @override
  List<Object?> get props => [httpIpFallback];
}

class SubmitWifiCredentialsEvent extends BleProvisioningEvent {
  final String ssid;
  final String password;
  final String? httpIpFallback;

  const SubmitWifiCredentialsEvent({
    required this.ssid,
    required this.password,
    this.httpIpFallback,
  });

  @override
  List<Object?> get props => [ssid, password, httpIpFallback];
}

class ResetProvisioningStateEvent extends BleProvisioningEvent {}
