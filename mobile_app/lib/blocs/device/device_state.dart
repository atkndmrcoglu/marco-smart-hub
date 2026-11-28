import 'package:equatable/equatable.dart';
import '../../models/device_state_model.dart';

enum ConnectionMedium {
  disconnected,
  wifiWebSocket,
  bleGatt,
}

class DeviceBlocState extends Equatable {
  final DeviceStateModel device;
  final ConnectionMedium connectionMedium;
  final bool isConnecting;
  final String? error;

  const DeviceBlocState({
    this.device = const DeviceStateModel(),
    this.connectionMedium = ConnectionMedium.disconnected,
    this.isConnecting = false,
    this.error,
  });

  bool get isConnected => connectionMedium != ConnectionMedium.disconnected;
  bool get isWifi => connectionMedium == ConnectionMedium.wifiWebSocket;
  bool get isBle => connectionMedium == ConnectionMedium.bleGatt;

  DeviceBlocState copyWith({
    DeviceStateModel? device,
    ConnectionMedium? connectionMedium,
    bool? isConnecting,
    String? error,
  }) {
    return DeviceBlocState(
      device: device ?? this.device,
      connectionMedium: connectionMedium ?? this.connectionMedium,
      isConnecting: isConnecting ?? this.isConnecting,
      error: error,
    );
  }

  @override
  List<Object?> get props => [
        device,
        connectionMedium,
        isConnecting,
        error,
      ];
}
