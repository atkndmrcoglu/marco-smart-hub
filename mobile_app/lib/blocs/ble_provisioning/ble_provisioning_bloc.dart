import 'dart:async';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../../services/ble_service.dart';
import 'ble_provisioning_event.dart';
import 'ble_provisioning_state.dart';

class BleProvisioningBloc extends Bloc<BleProvisioningEvent, BleProvisioningState> {
  final BleService _bleService;
  StreamSubscription? _scanSub;
  StreamSubscription? _statusSub;

  BleProvisioningBloc({required BleService bleService})
      : _bleService = bleService,
        super(const BleProvisioningState()) {
    on<StartBleScanEvent>(_onStartScan);
    on<StopBleScanEvent>(_onStopScan);
    on<ConnectToHubEvent>(_onConnectToHub);
    on<SubmitWifiCredentialsEvent>(_onSubmitWifiCredentials);
    on<ResetProvisioningStateEvent>(_onReset);
  }

  Future<void> _onStartScan(StartBleScanEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(status: BleProvisioningStatus.scanning, discoveredDevices: []));
    await _scanSub?.cancel();

    _scanSub = _bleService.scanForHub().listen((results) {
      add(_ScanResultsUpdatedInternal(results));
    });
  }

  Future<void> _onStopScan(StopBleScanEvent event, Emitter<BleProvisioningState> emit) async {
    await _bleService.stopScan();
    await _scanSub?.cancel();
    emit(state.copyWith(status: BleProvisioningStatus.idle));
  }

  Future<void> _onConnectToHub(ConnectToHubEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(status: BleProvisioningStatus.connecting));
    await _bleService.stopScan();

    bool connected = await _bleService.connect(event.device);
    if (connected) {
      emit(state.copyWith(
        status: BleProvisioningStatus.connected,
        connectedDevice: event.device,
      ));

      // Listen for Wi-Fi provisioning results from the hub
      await _statusSub?.cancel();
      _statusSub = _bleService.listenWifiStatus().listen((data) {
        if (data['status'] == 'connected') {
          add(_WifiProvisioningSuccessInternal(
            ip: data['ip'] ?? '',
            ssid: data['ssid'] ?? '',
          ));
        } else if (data['status'] == 'failed') {
          add(_WifiProvisioningFailedInternal(data['error'] ?? 'Wi-Fi connection failed'));
        }
      });
    } else {
      emit(state.copyWith(
        status: BleProvisioningStatus.error,
        errorMessage: "Failed to connect to Marco Hub via Bluetooth.",
      ));
    }
  }

  Future<void> _onSubmitWifiCredentials(
      SubmitWifiCredentialsEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(status: BleProvisioningStatus.provisioning, ssid: event.ssid));
    try {
      await _bleService.sendWifiCredentials(event.ssid, event.password);
    } catch (e) {
      emit(state.copyWith(
        status: BleProvisioningStatus.error,
        errorMessage: "Error sending credentials: $e",
      ));
    }
  }

  void _onReset(ResetProvisioningStateEvent event, Emitter<BleProvisioningState> emit) {
    emit(const BleProvisioningState());
  }

  @override
  Future<void> close() {
    _scanSub?.cancel();
    _statusSub?.cancel();
    return super.close();
  }
}

// Internal events for stream bridging
class _ScanResultsUpdatedInternal extends BleProvisioningEvent {
  final dynamic results;
  const _ScanResultsUpdatedInternal(this.results);
}

class _WifiProvisioningSuccessInternal extends BleProvisioningEvent {
  final String ip;
  final String ssid;
  const _WifiProvisioningSuccessInternal({required this.ip, required this.ssid});
}

class _WifiProvisioningFailedInternal extends BleProvisioningEvent {
  final String error;
  const _WifiProvisioningFailedInternal(this.error);
}
