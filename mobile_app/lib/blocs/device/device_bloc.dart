import 'dart:async';
import 'dart:convert';
import 'package:file_picker/file_picker.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import 'package:shared_preferences/shared_preferences.dart';
import '../../models/device_state_model.dart';
import '../../services/api_service.dart';
import '../../services/ble_service.dart';
import '../../services/local_audio_streamer.dart';
import 'device_event.dart';
import 'device_state.dart';

class DeviceBloc extends Bloc<DeviceEvent, DeviceBlocState> {
  static const String _prefKeyHubIp = 'marco_hub_ip';

  final ApiService _apiService;
  final BleService _bleService;
  final LocalAudioStreamerService _audioStreamer = LocalAudioStreamerService();
  StreamSubscription? _wsSubscription;
  StreamSubscription? _bleStateSubscription;
  Timer? _brightnessDebounce;
  Timer? _colorDebounce;
  Timer? _volumeDebounce;
  String _lastActiveLedMode = 'solid';
  int _lastLocalLedChangeMs = 0;
  int _lastLocalVolumeChangeMs = 0;
  String? _currentIp;

  String? get currentIp => _currentIp;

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
    on<PlayMusicPresetEvent>(_onPlayPreset);
    on<PlayCustomUrlEvent>(_onPlayCustomUrl);
    on<PickAndSendLocalSongEvent>(_onPickAndSendLocalSong);
    on<NextMusicStationEvent>(_onNextStation);
    on<StopMusicEvent>(_onStopMusic);
    on<TriggerHardwareSelfTestEvent>(_onTriggerTest);
    on<FactoryResetDeviceEvent>(_onFactoryReset);
  }

  Future<void> _onConnect(ConnectDeviceEvent event, Emitter<DeviceBlocState> emit) async {
    emit(state.copyWith(isConnecting: true, error: null));

    final prefs = await SharedPreferences.getInstance();
    if (event.ip != null && event.ip!.isNotEmpty && event.ip != '0.0.0.0') {
      _currentIp = event.ip;
      if (event.ip != '192.168.4.1') {
        await prefs.setString(_prefKeyHubIp, _currentIp!);
      }
    } else {
      _currentIp ??= prefs.getString(_prefKeyHubIp);
    }

    final candidates = <String>{
      if (_currentIp != null && _currentIp!.isNotEmpty && _currentIp != '0.0.0.0') _currentIp!,
      'marcopod.local',
      'marco-hub.local',
      '192.168.4.1',
    }.toList();

    // 1. Try Wi-Fi (REST + WebSocket) first
    for (final host in candidates) {
      try {
        final initialStatus = await _apiService.getStatus(host);
        if (initialStatus != null) {
          final model = DeviceStateModel.fromJson(initialStatus);
          final resolvedHost =
              (model.ip.isNotEmpty && model.ip != '0.0.0.0') ? model.ip : host;
          _currentIp = resolvedHost;
          if (resolvedHost != '192.168.4.1') {
            await prefs.setString(_prefKeyHubIp, resolvedHost);
          }

          await _wsSubscription?.cancel();
          _wsSubscription = _apiService.connectWebSocket(resolvedHost).listen((json) {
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
        print("Wi-Fi connection failed for $host: $e");
      }
    }

    // 2. Fallback to BLE GATT direct control
    if (_bleService.isConnected) {
      DeviceStateModel initialModel = state.device.copyWith(bleConnected: true);
      final rawJson = await _bleService.readDeviceState();
      if (rawJson != null) {
        try {
          initialModel = DeviceStateModel.fromJson(jsonDecode(rawJson));
          if (initialModel.wifiConnected &&
              initialModel.ip.isNotEmpty &&
              initialModel.ip != '0.0.0.0' &&
              initialModel.ip != '192.168.4.1') {
            _currentIp = initialModel.ip;
            await prefs.setString(_prefKeyHubIp, initialModel.ip);
          }
        } catch (_) {}
      }

      await _bleStateSubscription?.cancel();
      _bleStateSubscription = _bleService.listenDeviceState().listen((jsonStr) {
        try {
          final json = jsonDecode(jsonStr);
          add(UpdateDeviceStateFromRemoteEvent(DeviceStateModel.fromJson(json)));
        } catch (_) {}
      });

      emit(state.copyWith(
        device: initialModel,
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
    final now = DateTime.now().millisecondsSinceEpoch;
    var incoming = event.model;
    // Prevent stale in-flight echoes from snapping sliders/colors back while dragging
    if (now - _lastLocalLedChangeMs < 700) {
      incoming = incoming.copyWith(
        ledR: state.device.ledR,
        ledG: state.device.ledG,
        ledB: state.device.ledB,
        ledBrightness: state.device.ledBrightness,
        ledMode: state.device.ledMode,
      );
    }
    if (now - _lastLocalVolumeChangeMs < 700) {
      incoming = incoming.copyWith(volume: state.device.volume);
    }
    emit(state.copyWith(device: incoming));
  }

  Future<void> _onToggleLight(ToggleLightEvent event, Emitter<DeviceBlocState> emit) async {
    final nextState = event.targetState ?? !state.device.light;
    _lastLocalLedChangeMs = DateTime.now().millisecondsSinceEpoch;
    if (!nextState) {
      if (state.device.ledMode != 'off') {
        _lastActiveLedMode = state.device.ledMode;
      }
      emit(state.copyWith(
        device: state.device.copyWith(light: false, ledMode: 'off'),
      ));
      await _dispatchControl({
        'light': false,
        'led': {'mode': 'off'},
      }, emit);
    } else {
      final restoreMode = _lastActiveLedMode == 'off' ? 'solid' : _lastActiveLedMode;
      emit(state.copyWith(
        device: state.device.copyWith(light: true, ledMode: restoreMode),
      ));
      await _dispatchControl({
        'light': true,
        'led': {'mode': restoreMode},
      }, emit);
    }
  }

  Future<void> _onToggleFan(ToggleFanEvent event, Emitter<DeviceBlocState> emit) async {
    final nextState = event.targetState ?? !state.device.fan;
    emit(state.copyWith(device: state.device.copyWith(fan: nextState)));
    await _dispatchControl({'fan': nextState}, emit);
  }

  Future<void> _onSetVolume(SetVolumeEvent event, Emitter<DeviceBlocState> emit) async {
    _lastLocalVolumeChangeMs = DateTime.now().millisecondsSinceEpoch;
    emit(state.copyWith(device: state.device.copyWith(volume: event.volume)));
    _volumeDebounce?.cancel();
    _volumeDebounce = Timer(const Duration(milliseconds: 60), () {
      _dispatchFast({'volume': event.volume});
    });
  }

  Future<void> _onToggleMute(ToggleMuteEvent event, Emitter<DeviceBlocState> emit) async {
    final next = !state.device.muted;
    emit(state.copyWith(device: state.device.copyWith(muted: next)));
    await _dispatchControl({'muted': next}, emit);
  }

  Future<void> _onSetLedColor(SetLedColorEvent event, Emitter<DeviceBlocState> emit) async {
    _lastLocalLedChangeMs = DateTime.now().millisecondsSinceEpoch;
    final nextMode = (state.device.ledMode == 'off' || state.device.ledMode == 'rainbow')
        ? 'solid'
        : state.device.ledMode;
    _lastActiveLedMode = nextMode;
    emit(state.copyWith(
        device: state.device.copyWith(
            light: true,
            ledR: event.r,
            ledG: event.g,
            ledB: event.b,
            ledMode: nextMode)));
    _colorDebounce?.cancel();
    _colorDebounce = Timer(const Duration(milliseconds: 50), () {
      _dispatchFast({
        'light': true,
        'led': {
          'r': event.r,
          'g': event.g,
          'b': event.b,
          'mode': nextMode,
        }
      });
    });
  }

  Future<void> _onSetLedBrightness(
      SetLedBrightnessEvent event, Emitter<DeviceBlocState> emit) async {
    _lastLocalLedChangeMs = DateTime.now().millisecondsSinceEpoch;
    emit(state.copyWith(device: state.device.copyWith(ledBrightness: event.brightness)));
    _brightnessDebounce?.cancel();
    _brightnessDebounce = Timer(const Duration(milliseconds: 60), () {
      _dispatchFast({
        'led': {
          'brightness': event.brightness,
        }
      });
    });
  }

  Future<void> _onSetLedMode(SetLedModeEvent event, Emitter<DeviceBlocState> emit) async {
    _lastLocalLedChangeMs = DateTime.now().millisecondsSinceEpoch;
    if (event.mode != 'off') {
      _lastActiveLedMode = event.mode;
    }
    emit(state.copyWith(
        device: state.device.copyWith(
            light: event.mode != 'off', ledMode: event.mode)));
    await _dispatchControl({
      'light': event.mode != 'off',
      'led': {
        'mode': event.mode,
      }
    }, emit);
  }

  Future<void> _onPlayPreset(PlayMusicPresetEvent event, Emitter<DeviceBlocState> emit) async {
    emit(state.copyWith(
      device: state.device.copyWith(
        musicPlaying: true,
        musicTitle: event.name,
        musicPreset: event.index,
      ),
    ));
    await _dispatchControl({
      'music': {'action': 'preset', 'index': event.index}
    }, emit);
  }

  Future<void> _onPlayCustomUrl(PlayCustomUrlEvent event, Emitter<DeviceBlocState> emit) async {
    emit(state.copyWith(
      device: state.device.copyWith(
        musicPlaying: true,
        musicTitle: event.title,
        musicUrl: event.url,
      ),
    ));
    await _dispatchControl({
      'music': {'action': 'play', 'url': event.url, 'title': event.title}
    }, emit);
  }

  Future<void> _onPickAndSendLocalSong(
      PickAndSendLocalSongEvent event, Emitter<DeviceBlocState> emit) async {
    final result = await FilePicker.platform.pickFiles(
      type: FileType.custom,
      allowedExtensions: ['mp3', 'wav'],
    );
    if (result == null || result.files.isEmpty) return;

    final picked = result.files.single;
    final path = picked.path;
    if (path == null) return;

    final songUrl = await _audioStreamer.hostAudioFile(
      path,
      targetHubIp: _currentIp ?? state.device.ip,
    );
    if (songUrl == null) {
      emit(state.copyWith(
          error: "Ensure your iPhone and Marco Hub are on the same Wi-Fi network."));
      return;
    }

    final cleanTitle = picked.name.replaceAll(RegExp(r'\.(mp3|wav)$', caseSensitive: false), '');
    emit(state.copyWith(
      device: state.device.copyWith(
        musicPlaying: true,
        musicTitle: cleanTitle,
        musicUrl: songUrl,
      ),
    ));
    await _dispatchControl({
      'music': {'action': 'play', 'url': songUrl, 'title': cleanTitle}
    }, emit);
  }

  Future<void> _onNextStation(NextMusicStationEvent event, Emitter<DeviceBlocState> emit) async {
    await _dispatchControl({
      'music': {'action': 'next'}
    }, emit);
  }

  Future<void> _onStopMusic(StopMusicEvent event, Emitter<DeviceBlocState> emit) async {
    emit(state.copyWith(
      device: state.device.copyWith(musicPlaying: false, musicTitle: 'Stopped'),
    ));
    await _dispatchControl({
      'music': {'action': 'stop'}
    }, emit);
  }

  Future<void> _onTriggerTest(
      TriggerHardwareSelfTestEvent event, Emitter<DeviceBlocState> emit) async {
    if (state.isWifi && _currentIp != null) {
      await _apiService.triggerTest(_currentIp!);
    } else if (_bleService.isConnected) {
      await _bleService.sendCommand(jsonEncode({'action': 'self_test'}));
    }
  }

  Future<void> _onFactoryReset(
      FactoryResetDeviceEvent event, Emitter<DeviceBlocState> emit) async {
    if (state.isWifi && _currentIp != null) {
      await _apiService.triggerReset(_currentIp!);
    } else if (_bleService.isConnected) {
      await _bleService.sendCommand(jsonEncode({'action': 'factory_reset'}));
    }
    final prefs = await SharedPreferences.getInstance();
    await prefs.remove(_prefKeyHubIp);
    _currentIp = null;
    add(DisconnectDeviceEvent());
  }

  // Fast fire-and-forget dispatch for continuous slider drags (WS -> BLE -> HTTP)
  Future<void> _dispatchFast(Map<String, dynamic> payload) async {
    if (_apiService.isWsConnected) {
      _apiService.sendWsMessage(payload);
      return;
    }
    if (_bleService.isConnected) {
      await _bleService.sendStateOverBle(jsonEncode(payload));
      return;
    }
    if (_currentIp != null && _currentIp!.isNotEmpty && _currentIp != '0.0.0.0') {
      await _apiService.sendControl(_currentIp!, payload);
    }
  }

  // Reliable Dual Dispatch: WebSocket first (instant), HTTP REST fallback, then BLE GATT
  Future<void> _dispatchControl(
      Map<String, dynamic> payload, Emitter<DeviceBlocState> emit) async {
    // 1. If WebSocket is connected, send immediately without blocking on HTTP POST
    if (_apiService.isWsConnected) {
      _apiService.sendWsMessage(payload);
      return;
    }

    // 2. If Wi-Fi host is known, send via HTTP POST /api/control & reconnect WS
    if (_currentIp != null && _currentIp!.isNotEmpty && _currentIp != '0.0.0.0') {
      final updatedJson = await _apiService.sendControl(_currentIp!, payload);
      if (updatedJson != null) {
        final updatedModel = DeviceStateModel.fromJson(updatedJson);
        emit(state.copyWith(
          device: updatedModel,
          connectionMedium: ConnectionMedium.wifiWebSocket,
        ));
        _wsSubscription?.cancel();
        _wsSubscription = _apiService.connectWebSocket(_currentIp!).listen((json) {
          add(UpdateDeviceStateFromRemoteEvent(DeviceStateModel.fromJson(json)));
        });
        return;
      }
    }

    // 3. Fallback to BLE GATT
    if (_bleService.isConnected) {
      final ok = await _bleService.sendStateOverBle(jsonEncode(payload));
      if (ok) {
        if (state.connectionMedium != ConnectionMedium.bleGatt) {
          emit(state.copyWith(connectionMedium: ConnectionMedium.bleGatt));
        }
        return;
      }
    }

    // 4. Try mDNS or SoftAP IP once automatically if disconnected
    for (final host in ['marcopod.local', 'marco-hub.local', '192.168.4.1']) {
      final updatedJson = await _apiService.sendControl(host, payload);
      if (updatedJson != null) {
        _currentIp = host;
        emit(state.copyWith(
          device: DeviceStateModel.fromJson(updatedJson),
          connectionMedium: ConnectionMedium.wifiWebSocket,
        ));
        return;
      }
    }
  }

  @override
  Future<void> close() {
    _brightnessDebounce?.cancel();
    _colorDebounce?.cancel();
    _volumeDebounce?.cancel();
    _wsSubscription?.cancel();
    _bleStateSubscription?.cancel();
    _apiService.disconnectWebSocket();
    _audioStreamer.dispose();
    return super.close();
  }
}
