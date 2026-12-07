import 'dart:convert';
import 'package:equatable/equatable.dart';

class DeviceStateModel extends Equatable {
  final bool light;
  final bool fan;
  final int volume;
  final bool muted;
  final int ledR;
  final int ledG;
  final int ledB;
  final int ledBrightness;
  final String ledMode;
  final String visualState;
  final String voiceFeedback;
  final bool wifiConnected;
  final String ip;
  final String ssid;
  final int rssi;
  final bool bleConnected;
  final String fwVersion;
  final bool musicPlaying;
  final String musicTitle;
  final String musicUrl;
  final int musicPreset;

  const DeviceStateModel({
    this.light = false,
    this.fan = false,
    this.volume = 70,
    this.muted = false,
    this.ledR = 0,
    this.ledG = 242,
    this.ledB = 254,
    this.ledBrightness = 128,
    this.ledMode = 'breathing',
    this.visualState = 'idle_listening',
    this.voiceFeedback = 'Ready',
    this.wifiConnected = false,
    this.ip = '0.0.0.0',
    this.ssid = '',
    this.rssi = 0,
    this.bleConnected = false,
    this.fwVersion = '1.0.0',
    this.musicPlaying = false,
    this.musicTitle = 'Stopped',
    this.musicUrl = '',
    this.musicPreset = 0,
  });

  factory DeviceStateModel.fromJson(Map<String, dynamic> json) {
    final Map<String, dynamic> led = json['led'] is Map<String, dynamic>
        ? json['led'] as Map<String, dynamic>
        : {};
    final Map<String, dynamic> music = json['music'] is Map<String, dynamic>
        ? json['music'] as Map<String, dynamic>
        : {};

    return DeviceStateModel(
      light: json['light'] ?? false,
      fan: json['fan'] ?? false,
      volume: (json['volume'] as num?)?.toInt() ?? 70,
      muted: json['muted'] ?? false,
      ledR: (led['r'] as num?)?.toInt() ?? 0,
      ledG: (led['g'] as num?)?.toInt() ?? 242,
      ledB: (led['b'] as num?)?.toInt() ?? 254,
      ledBrightness: (led['brightness'] as num?)?.toInt() ?? 128,
      ledMode: led['mode']?.toString() ?? 'breathing',
      visualState: json['visual']?.toString() ?? 'idle_listening',
      voiceFeedback: json['voice_feedback']?.toString() ?? 'Ready',
      wifiConnected: json['wifi_connected'] ?? false,
      ip: json['ip']?.toString() ?? '0.0.0.0',
      ssid: json['ssid']?.toString() ?? '',
      rssi: (json['rssi'] as num?)?.toInt() ?? 0,
      bleConnected: json['ble_connected'] ?? false,
      fwVersion: json['fw_version']?.toString() ?? '1.0.0',
      musicPlaying: music['playing'] ?? false,
      musicTitle: music['title']?.toString() ?? 'Stopped',
      musicUrl: music['url']?.toString() ?? '',
      musicPreset: (music['preset'] as num?)?.toInt() ?? 0,
    );
  }

  Map<String, dynamic> toJson() {
    return {
      'light': light,
      'fan': fan,
      'volume': volume,
      'muted': muted,
      'led': {
        'r': ledR,
        'g': ledG,
        'b': ledB,
        'brightness': ledBrightness,
        'mode': ledMode,
      },
      'music': {
        'playing': musicPlaying,
        'title': musicTitle,
        'url': musicUrl,
        'preset': musicPreset,
      },
      'visual': visualState,
      'voice_feedback': voiceFeedback,
      'wifi_connected': wifiConnected,
      'ip': ip,
      'ssid': ssid,
      'rssi': rssi,
      'ble_connected': bleConnected,
      'fw_version': fwVersion,
    };
  }

  String toJsonString() => jsonEncode(toJson());

  DeviceStateModel copyWith({
    bool? light,
    bool? fan,
    int? volume,
    bool? muted,
    int? ledR,
    int? ledG,
    int? ledB,
    int? ledBrightness,
    String? ledMode,
    String? visualState,
    String? voiceFeedback,
    bool? wifiConnected,
    String? ip,
    String? ssid,
    int? rssi,
    bool? bleConnected,
    String? fwVersion,
    bool? musicPlaying,
    String? musicTitle,
    String? musicUrl,
    int? musicPreset,
  }) {
    return DeviceStateModel(
      light: light ?? this.light,
      fan: fan ?? this.fan,
      volume: volume ?? this.volume,
      muted: muted ?? this.muted,
      ledR: ledR ?? this.ledR,
      ledG: ledG ?? this.ledG,
      ledB: ledB ?? this.ledB,
      ledBrightness: ledBrightness ?? this.ledBrightness,
      ledMode: ledMode ?? this.ledMode,
      visualState: visualState ?? this.visualState,
      voiceFeedback: voiceFeedback ?? this.voiceFeedback,
      wifiConnected: wifiConnected ?? this.wifiConnected,
      ip: ip ?? this.ip,
      ssid: ssid ?? this.ssid,
      rssi: rssi ?? this.rssi,
      bleConnected: bleConnected ?? this.bleConnected,
      fwVersion: fwVersion ?? this.fwVersion,
      musicPlaying: musicPlaying ?? this.musicPlaying,
      musicTitle: musicTitle ?? this.musicTitle,
      musicUrl: musicUrl ?? this.musicUrl,
      musicPreset: musicPreset ?? this.musicPreset,
    );
  }

  @override
  List<Object?> get props => [
        light,
        fan,
        volume,
        muted,
        ledR,
        ledG,
        ledB,
        ledBrightness,
        ledMode,
        visualState,
        voiceFeedback,
        wifiConnected,
        ip,
        ssid,
        rssi,
        bleConnected,
        fwVersion,
        musicPlaying,
        musicTitle,
        musicUrl,
        musicPreset,
      ];
}
