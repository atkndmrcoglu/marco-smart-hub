import 'dart:async';
import 'dart:convert';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../../models/device_state_model.dart';
import '../../services/api_service.dart';
import '../../services/ble_service.dart';
import 'device_event.dart';
import 'device_state.dart';

class DeviceBloc extends Bloc<DeviceEvent, DeviceBlocState> {
  final ApiService _apiService;
  final BleService _bleService;
  StreamSubscription? _wsSubscription;
  StreamSubscription? _bleStateSubscription;
  String? _currentIp;

  DeviceBloc({
    required ApiService apiService,
    required BleService bleService,
  })  : _apiService = apiService,
        _bleService = bleService,
        super(const DeviceBlocState()) {
    on<ConnectDeviceEvent>(_onConnect);
    on<DisconnectDeviceEvent>(_onDisconnect);
    on<UpdateDeviceStateFromRemoteEvent>(_onUpdateFromRemote);
    on<ToggleLightEvent>(_onToggleLight);
    on<ToggleFanEvent>(_onToggleFan);
    on<SetVolumeEvent>(_onSetVolume);
    on<ToggleMuteEvent>(_onToggleMute);
    on<SetLedColorEvent>(_onSetLedColor);
    on<SetLedBrightnessEvent>(_onSetLedBrightness);
    on<SetLedModeEvent>(_onSetLedMode);
    on<TriggerHardwareSelfTestEvent>(_onTriggerTest);
    on<FactoryResetDeviceEvent>(_onFactoryReset);
  }

  Future<void> _onConnect(ConnectDeviceEvent event, Emitter<DeviceBlocState> emit) async {
    emit(state.copyWith(isConnecting: true, error: null));
    _currentIp = event.ip ?? _currentIp;

    // 1. Try Wi-Fi WebSocket first if IP is known
    if (_currentIp != null && _currentIp!.isNotEmpty && _currentIp != '0.0.0.0') {
      try {
        final initialStatus = await _apiService.getStatus(_currentIp!);
        if (initialStatus != null) {
          final model = DeviceStateModel.fromJson(initialStatus);

          _wsSubscription?.cancel();
          _wsSubscription = _apiService.connectWebSocket(_currentIp!).listen((json) {
            add(UpdateDeviceStateFromRemoteEvent(DeviceStateModel.fromJson(json)));
          });

          emit(state.copyWith(
            device: model,
            connectionMedium: ConnectionMedium.wifiWebSocket,
            isConnecting: false,
          ));
          return;
        }
      } catch (e) {
        print("Wi-Fi connection failed: $e, falling back to BLE if available");
      }
    }

    // 2. Fallback to BLE GATT direct control
    if (_bleService.isConnected) {
      _bleStateSubscription?.cancel();
      _bleStateSubscription = _bleService.listenDeviceState().listen((jsonStr) {
        try {
          final json = jsonDecode(jsonStr);
          add(UpdateDeviceStateFromRemoteEvent(DeviceStateModel.fromJson(json)));
        } catch (_) {}
      });

      emit(state.copyWith(
        connectionMedium: ConnectionMedium.bleGatt,
        isConnecting: false,
      ));
      return;
    }

    emit(state.copyWith(
      connectionMedium: ConnectionMedium.disconnected,
      isConnecting: false,
      error: "Unable to reach Marco Hub via Wi-Fi or Bluetooth",
    ));
  }

  void _onDisconnect(DisconnectDeviceEvent event, Emitter<DeviceBlocState> emit) {
    _wsSubscription?.cancel();
    _bleStateSubscription?.cancel();
    _apiService.disconnectWebSocket();
    emit(state.copyWith(connectionMedium: ConnectionMedium.disconnected));
  }

  void _onUpdateFromRemote(UpdateDeviceStateFromRemoteEvent event, Emitter<DeviceBlocState> emit) {
    emit(state.copyWith(device: event.model));
  }

  Future<void> _onToggleLight(ToggleLightEvent event, Emitter<DeviceBlocState> emit) async {
    final nextState = event.targetState ?? !state.device.light;
    // Optimistic UI update
    final updated = state.device.copyWith(light: nextState);
    emit(state.copyWith(device: updated));

    await _dispatchControl({'light': nextState});
  }

  Future<void> _onToggleFan(ToggleFanEvent event, Emitter<DeviceBlocState> emit) async {
    final nextState = event.targetState ?? !state.device.fan;
    // Optimistic UI update
    final updated = state.device.copyWith(fan: nextState);
    emit(state.copyWith(device: updated));

    await _dispatchControl({'fan': nextState});
  }

  Future<void> _onSetVolume(SetVolumeEvent event, Emitter<DeviceBlocState> emit) async {
    final updated = state.device.copyWith(volume: event.volume);
    emit(state.copyWith(device: updated));

    await _dispatchControl({'volume': event.volume});
  }

  Future<void> _onToggleMute(ToggleMuteEvent event, Emitter<DeviceBlocState> emit) async {
    final next = !state.device.muted;
    final updated = state.device.copyWith(muted: next);
    emit(state.copyWith(device: updated));

    await _dispatchControl({'muted': next});
  }

  Future<void> _onSetLedColor(SetLedColorEvent event, Emitter<DeviceBlocState> emit) async {
    final updated = state.device.copyWith(ledR: event.r, ledG: event.g, ledB: event.b);
    emit(state.copyWith(device: updated));

    await _dispatchControl({
      'led': {
        'r': event.r,
        'g': event.g,
        'b': event.b,
        'brightness': state.device.ledBrightness,
        'mode': state.device.ledMode,
      }
    });
  }

  Future<void> _onSetLedBrightness(SetLedBrightnessEvent event, Emitter<DeviceBlocState> emit) async {
    final updated = state.device.copyWith(ledBrightness: event.brightness);
    emit(state.copyWith(device: updated));

    await _dispatchControl({
      'led': {
        'r': state.device.ledR,
        'g': state.device.ledG,
        'b': state.device.ledB,
        'brightness': event.brightness,
        'mode': state.device.ledMode,
      }
    });
  }

  Future<void> _onSetLedMode(SetLedModeEvent event, Emitter<DeviceBlocState> emit) async {
    final updated = state.device.copyWith(ledMode: event.mode);
    emit(state.copyWith(device: updated));

    await _dispatchControl({
      'led': {
        'r': state.device.ledR,
        'g': state.device.ledG,
        'b': state.device.ledB,
        'brightness': state.device.ledBrightness,
        'mode': event.mode,
      }
    });
  }

  Future<void> _onTriggerTest(TriggerHardwareSelfTestEvent event, Emitter<DeviceBlocState> emit) async {
    if (state.isWifi && _currentIp != null) {
      await _apiService.triggerTest(_currentIp!);
    } else if (state.isBle) {
      await _bleService.sendCommand(jsonEncode({'action': 'self_test'}));
    }
  }

  Future<void> _onFactoryReset(FactoryResetDeviceEvent event, Emitter<DeviceBlocState> emit) async {
    if (state.isWifi && _currentIp != null) {
      await _apiService.triggerReset(_currentIp!);
    } else if (state.isBle) {
      await _bleService.sendCommand(jsonEncode({'action': 'factory_reset'}));
    }
    add(DisconnectDeviceEvent());
  }

  // Dual Dispatch: Dispatches via WebSocket (or HTTP) or BLE GATT fallback
  Future<void> _dispatchControl(Map<String, dynamic> payload) async {
    if (state.isWifi) {
      _apiService.sendWsMessage(payload);
    } else if (state.isBle) {
      await _bleService.sendStateOverBle(jsonEncode(payload));
    } else if (_currentIp != null) {
      await _apiService.sendControl(_currentIp!, payload);
    }
  }

  @override
  Future<void> close() {
    _wsSubscription?.cancel();
    _bleStateSubscription?.cancel();
    _apiService.disconnectWebSocket();
    return super.close();
  }
}
