import 'package:equatable/equatable.dart';
import '../../models/device_state_model.dart';

abstract class DeviceEvent extends Equatable {
  const DeviceEvent();

  @override
  List<Object?> get props => [];
}

class ConnectDeviceEvent extends DeviceEvent {
  final String? ip;
  const ConnectDeviceEvent({this.ip});

  @override
  List<Object?> get props => [ip];
}

class DisconnectDeviceEvent extends DeviceEvent {}

class UpdateDeviceStateFromRemoteEvent extends DeviceEvent {
  final DeviceStateModel model;
  const UpdateDeviceStateFromRemoteEvent(this.model);

  @override
  List<Object?> get props => [model];
}

class ToggleLightEvent extends DeviceEvent {
  final bool? targetState;
  const ToggleLightEvent({this.targetState});

  @override
  List<Object?> get props => [targetState];
}

class ToggleFanEvent extends DeviceEvent {
  final bool? targetState;
  const ToggleFanEvent({this.targetState});

  @override
  List<Object?> get props => [targetState];
}

class SetVolumeEvent extends DeviceEvent {
  final int volume;
  const SetVolumeEvent(this.volume);

  @override
  List<Object?> get props => [volume];
}

class ToggleMuteEvent extends DeviceEvent {}

class SetLedColorEvent extends DeviceEvent {
  final int r;
  final int g;
  final int b;
  const SetLedColorEvent({required this.r, required this.g, required this.b});

  @override
  List<Object?> get props => [r, g, b];
}

class SetLedBrightnessEvent extends DeviceEvent {
  final int brightness;
  const SetLedBrightnessEvent(this.brightness);

  @override
  List<Object?> get props => [brightness];
}

class SetLedModeEvent extends DeviceEvent {
  final String mode;
  const SetLedModeEvent(this.mode);

  @override
  List<Object?> get props => [mode];
}

class PlayMusicPresetEvent extends DeviceEvent {
  final int index;
  final String name;
  const PlayMusicPresetEvent({required this.index, required this.name});

  @override
  List<Object?> get props => [index, name];
}

class PlayCustomUrlEvent extends DeviceEvent {
  final String url;
  final String title;
  const PlayCustomUrlEvent({required this.url, required this.title});

  @override
  List<Object?> get props => [url, title];
}

class PickAndSendLocalSongEvent extends DeviceEvent {}

class NextMusicStationEvent extends DeviceEvent {}

class StopMusicEvent extends DeviceEvent {}

class TriggerHardwareSelfTestEvent extends DeviceEvent {}

class FactoryResetDeviceEvent extends DeviceEvent {}
