import 'dart:async';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'package:flutter_blue_plus/flutter_blue_plus.dart';
import '../../services/api_service.dart';
import '../../services/ble_service.dart';
import 'ble_provisioning_event.dart';
import 'ble_provisioning_state.dart';

class BleProvisioningBloc extends Bloc<BleProvisioningEvent, BleProvisioningState> {
  final BleService _bleService;
  final ApiService _apiService;
  StreamSubscription<List<ScanResult>>? _scanSub;
  StreamSubscription<Map<String, dynamic>>? _statusSub;
  StreamSubscription<List<Map<String, dynamic>>>? _wifiScanSub;

  BleProvisioningBloc({
    required BleService bleService,
    required ApiService apiService,
  })  : _bleService = bleService,
        _apiService = apiService,
        super(const BleProvisioningState()) {
    on<StartBleScanEvent>(_onStartScan);
    on<StopBleScanEvent>(_onStopScan);
    on<ConnectToHubEvent>(_onConnectToHub);
    on<RequestWifiNetworksScanEvent>(_onRequestWifiScan);
    on<SubmitWifiCredentialsEvent>(_onSubmitWifiCredentials);
    on<ResetProvisioningStateEvent>(_onReset);
    on<_ScanResultsUpdatedInternal>(_onScanResultsUpdated);
    on<_WifiNetworksUpdatedInternal>(_onWifiNetworksUpdated);
    on<_WifiProvisioningSuccessInternal>(_onWifiSuccess);
    on<_WifiProvisioningFailedInternal>(_onWifiFailed);
  }

  Future<void> _onStartScan(StartBleScanEvent event, Emitter<BleProvisioningState> emit) async {
    // If already connected over BLE, go straight to Wi-Fi selection!
    if (_bleService.isConnected && _bleService.connectedDevice != null) {
      emit(state.copyWith(
        status: BleProvisioningStatus.connected,
        connectedDevice: _bleService.connectedDevice,
      ));
      add(const RequestWifiNetworksScanEvent());
      return;
    }

    emit(state.copyWith(status: BleProvisioningStatus.scanning, discoveredDevices: []));
    await _scanSub?.cancel();

    _scanSub = _bleService.scanForHub().listen(
      (results) => add(_ScanResultsUpdatedInternal(results)),
      onError: (err) => add(_WifiProvisioningFailedInternal("Bluetooth scan error: $err")),
    );
  }

  void _onScanResultsUpdated(
      _ScanResultsUpdatedInternal event, Emitter<BleProvisioningState> emit) {
    if (state.status == BleProvisioningStatus.scanning ||
        state.status == BleProvisioningStatus.hubFound) {
      emit(state.copyWith(discoveredDevices: event.results));
    }
  }

  Future<void> _onStopScan(StopBleScanEvent event, Emitter<BleProvisioningState> emit) async {
    await _bleService.stopScan();
    await _scanSub?.cancel();
    emit(state.copyWith(status: BleProvisioningStatus.idle));
  }

  Future<void> _onConnectToHub(ConnectToHubEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(status: BleProvisioningStatus.connecting));
    await _bleService.stopScan();
    await _scanSub?.cancel();

    bool connected = await _bleService.connect(event.device);
    if (connected) {
      emit(state.copyWith(
        status: BleProvisioningStatus.connected,
        connectedDevice: event.device,
      ));

      await _statusSub?.cancel();
      _statusSub = _bleService.listenWifiStatus().listen((data) {
        if (data['status'] == 'connected') {
          add(_WifiProvisioningSuccessInternal(
            ip: data['ip']?.toString() ?? '',
            ssid: data['ssid']?.toString() ?? '',
          ));
        } else if (data['status'] == 'failed') {
          add(_WifiProvisioningFailedInternal(
              data['error']?.toString() ?? 'Wi-Fi connection failed'));
        }
      });

      await _wifiScanSub?.cancel();
      _wifiScanSub = _bleService.listenWifiScanResults().listen((networks) {
        add(_WifiNetworksUpdatedInternal(networks));
      });

      // Automatically trigger 2.4 GHz Wi-Fi network scan on ESP32-C6
      add(const RequestWifiNetworksScanEvent());
    } else {
      emit(state.copyWith(
        status: BleProvisioningStatus.error,
        errorMessage: "Failed to connect to Marco Hub via Bluetooth.",
      ));
    }
  }

  Future<void> _onRequestWifiScan(
      RequestWifiNetworksScanEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(isScanningWifi: true));
    if (_bleService.isConnected) {
      await _bleService.requestWifiScan();
    } else if (event.httpIpFallback != null && event.httpIpFallback!.isNotEmpty) {
      final nets = await _apiService.scanWifiNetworks(event.httpIpFallback!);
      emit(state.copyWith(wifiNetworks: nets, isScanningWifi: false));
    } else {
      emit(state.copyWith(isScanningWifi: false));
    }
  }

  void _onWifiNetworksUpdated(
      _WifiNetworksUpdatedInternal event, Emitter<BleProvisioningState> emit) {
    emit(state.copyWith(wifiNetworks: event.networks, isScanningWifi: false));
  }

  Future<void> _onSubmitWifiCredentials(
      SubmitWifiCredentialsEvent event, Emitter<BleProvisioningState> emit) async {
    emit(state.copyWith(status: BleProvisioningStatus.provisioning, ssid: event.ssid));
    try {
      if (_bleService.isConnected) {
        await _bleService.sendWifiCredentials(event.ssid, event.password);
      } else if (event.httpIpFallback != null && event.httpIpFallback!.isNotEmpty) {
        final ok = await _apiService.configureWifi(
            event.httpIpFallback!, event.ssid, event.password);
        if (ok) {
          emit(state.copyWith(
            status: BleProvisioningStatus.provisionedSuccess,
            assignedIp: 'marco-hub.local',
            ssid: event.ssid,
          ));
        } else {
          emit(state.copyWith(
            status: BleProvisioningStatus.error,
            errorMessage: "Failed to send Wi-Fi credentials over HTTP.",
          ));
        }
      } else {
        emit(state.copyWith(
          status: BleProvisioningStatus.error,
          errorMessage: "Not connected to Marco Hub.",
        ));
      }
    } catch (e) {
      emit(state.copyWith(
        status: BleProvisioningStatus.error,
        errorMessage: "Error sending credentials: $e",
      ));
    }
  }

  void _onWifiSuccess(
      _WifiProvisioningSuccessInternal event, Emitter<BleProvisioningState> emit) {
    emit(state.copyWith(
      status: BleProvisioningStatus.provisionedSuccess,
      assignedIp: event.ip,
      ssid: event.ssid,
    ));
  }

  void _onWifiFailed(
      _WifiProvisioningFailedInternal event, Emitter<BleProvisioningState> emit) {
    emit(state.copyWith(
      status: BleProvisioningStatus.error,
      errorMessage: event.error,
    ));
  }

  void _onReset(ResetProvisioningStateEvent event, Emitter<BleProvisioningState> emit) {
    emit(const BleProvisioningState());
  }

  @override
  Future<void> close() {
    _scanSub?.cancel();
    _statusSub?.cancel();
    _wifiScanSub?.cancel();
    return super.close();
  }
}

class _ScanResultsUpdatedInternal extends BleProvisioningEvent {
  final List<ScanResult> results;
  const _ScanResultsUpdatedInternal(this.results);

  @override
  List<Object?> get props => [results];
}

class _WifiNetworksUpdatedInternal extends BleProvisioningEvent {
  final List<Map<String, dynamic>> networks;
  const _WifiNetworksUpdatedInternal(this.networks);

  @override
  List<Object?> get props => [networks];
}

class _WifiProvisioningSuccessInternal extends BleProvisioningEvent {
  final String ip;
  final String ssid;
  const _WifiProvisioningSuccessInternal({required this.ip, required this.ssid});

  @override
  List<Object?> get props => [ip, ssid];
}

class _WifiProvisioningFailedInternal extends BleProvisioningEvent {
  final String error;
  const _WifiProvisioningFailedInternal(this.error);

  @override
  List<Object?> get props => [error];
}
