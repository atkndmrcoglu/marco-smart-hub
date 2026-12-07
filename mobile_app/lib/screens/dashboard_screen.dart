import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../blocs/device/device_bloc.dart';
import '../blocs/device/device_event.dart';
import '../blocs/device/device_state.dart';
import '../constants/theme.dart';
import '../widgets/status_orb.dart';
import '../widgets/toggle_card.dart';
import '../widgets/slider_tile.dart';
import '../widgets/connection_badge.dart';
import 'provisioning_screen.dart';
import 'settings_screen.dart';

class DashboardScreen extends StatelessWidget {
  const DashboardScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: MarcoTheme.background,
      appBar: AppBar(
        title: const Text("Marco Hub"),
        actions: [
          BlocBuilder<DeviceBloc, DeviceBlocState>(
            builder: (context, state) {
              return Padding(
                padding: const EdgeInsets.only(right: 8.0),
                child: ConnectionBadge(
                  medium: state.connectionMedium,
                  ip: state.device.ip,
                  rssi: state.device.rssi,
                  onTap: () {
                    Navigator.of(context).push(
                      MaterialPageRoute(
                          builder: (_) => const ProvisioningScreen()),
                    );
                  },
                ),
              );
            },
          ),
          IconButton(
            icon: const Icon(Icons.settings_outlined,
                color: MarcoTheme.textPrimary),
            onPressed: () {
              Navigator.of(context).push(
                MaterialPageRoute(builder: (_) => const SettingsScreen()),
              );
            },
          ),
        ],
      ),
      body: BlocConsumer<DeviceBloc, DeviceBlocState>(
        listener: (context, state) {
          if (state.error != null && state.error!.isNotEmpty && state.isConnected) {
            ScaffoldMessenger.of(context).showSnackBar(
              SnackBar(content: Text(state.error!)),
            );
          }
        },
        builder: (context, state) {
          final device = state.device;

          return SingleChildScrollView(
            physics: const BouncingScrollPhysics(),
            padding:
                const EdgeInsets.symmetric(horizontal: 20.0, vertical: 12.0),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.center,
              children: [
                const SizedBox(height: 4),

                // Onboarding / Connect Banner when Disconnected or on Setup AP
                if (!state.isConnected || device.ip == '192.168.4.1') ...[
                  Container(
                    width: double.infinity,
                    margin: const EdgeInsets.only(bottom: 18),
                    padding: const EdgeInsets.all(16),
                    decoration: BoxDecoration(
                      color: MarcoTheme.surfaceCard,
                      borderRadius: BorderRadius.circular(20),
                      border: Border.all(
                          color: MarcoTheme.accentCyan.withOpacity(0.5)),
                    ),
                    child: Column(
                      children: [
                        Text(
                          !state.isConnected
                              ? "Marco Hub Not Connected"
                              : "Setup Home Wi-Fi for Standalone Mode",
                          style: const TextStyle(
                            color: MarcoTheme.textPrimary,
                            fontSize: 15,
                            fontWeight: FontWeight.bold,
                          ),
                        ),
                        const SizedBox(height: 6),
                        Text(
                          !state.isConnected
                              ? "Pair via Bluetooth LE to control Marco Hub & connect it to your Home Wi-Fi."
                              : "Connected to Setup AP. Link Marco to your Home Wi-Fi so it streams music & works without your phone.",
                          textAlign: TextAlign.center,
                          style: const TextStyle(
                            color: MarcoTheme.textSecondary,
                            fontSize: 12.5,
                          ),
                        ),
                        const SizedBox(height: 12),
                        Row(
                          children: [
                            Expanded(
                              child: ElevatedButton.icon(
                                style: ElevatedButton.styleFrom(
                                  backgroundColor: MarcoTheme.accentCyan,
                                  foregroundColor: Colors.black,
                                  padding:
                                      const EdgeInsets.symmetric(vertical: 12),
                                  shape: RoundedRectangleBorder(
                                    borderRadius: BorderRadius.circular(14),
                                  ),
                                ),
                                icon: Icon(
                                  !state.isConnected
                                      ? Icons.bluetooth_searching
                                      : Icons.wifi,
                                  size: 18,
                                ),
                                label: Text(
                                  !state.isConnected
                                      ? "Pair & Setup Home Wi-Fi"
                                      : "Configure Home Wi-Fi",
                                  style: const TextStyle(
                                      fontWeight: FontWeight.bold),
                                ),
                                onPressed: () {
                                  Navigator.of(context).push(
                                    MaterialPageRoute(
                                      builder: (_) =>
                                          const ProvisioningScreen(),
                                    ),
                                  );
                                },
                              ),
                            ),
                            const SizedBox(width: 10),
                            OutlinedButton(
                              style: OutlinedButton.styleFrom(
                                foregroundColor: MarcoTheme.textPrimary,
                                side: const BorderSide(
                                    color: MarcoTheme.surfaceBorder),
                                padding: const EdgeInsets.symmetric(
                                    vertical: 12, horizontal: 14),
                                shape: RoundedRectangleBorder(
                                  borderRadius: BorderRadius.circular(14),
                                ),
                              ),
                              onPressed: () {
                                context
                                    .read<DeviceBloc>()
                                    .add(const ConnectDeviceEvent());
                              },
                              child: const Icon(Icons.refresh, size: 20),
                            ),
                          ],
                        ),
                      ],
                    ),
                  ),
                ],

                // 1. HomePod Mini Status Orb
                StatusOrb(
                  visualState:
                      device.musicPlaying ? 'wake_word' : device.visualState,
                  size: 175,
                ),
                const SizedBox(height: 14),

                // 2. Voice & Playback Activity Banner
                Container(
                  padding:
                      const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
                  decoration: BoxDecoration(
                    color: MarcoTheme.surfaceCard,
                    borderRadius: BorderRadius.circular(20),
                    border: Border.all(color: MarcoTheme.surfaceBorder),
                  ),
                  child: Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      Icon(
                        device.musicPlaying ? Icons.music_note : Icons.mic,
                        color: MarcoTheme.accentCyan,
                        size: 16,
                      ),
                      const SizedBox(width: 8),
                      Flexible(
                        child: Text(
                          device.musicPlaying
                              ? "Playing: ${device.musicTitle}"
                              : (device.voiceFeedback.isNotEmpty
                                  ? device.voiceFeedback
                                  : "\"Hey Marco...\""),
                          overflow: TextOverflow.ellipsis,
                          style: const TextStyle(
                            color: MarcoTheme.textPrimary,
                            fontSize: 13,
                            fontWeight: FontWeight.w500,
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
                const SizedBox(height: 22),

                // 3. Dual MAX98357A Volume Control
                SliderTile(
                  title: "Speaker Volume",
                  icon: device.muted ? Icons.volume_off : Icons.volume_up,
                  value: device.muted ? 0.0 : device.volume.toDouble(),
                  activeColor: MarcoTheme.accentBlue,
                  onChanged: (val) {
                    context.read<DeviceBloc>().add(SetVolumeEvent(val.toInt()));
                  },
                  trailing: IconButton(
                    icon: Icon(
                      device.muted ? Icons.volume_off : Icons.volume_up,
                      color: device.muted
                          ? MarcoTheme.accentRuby
                          : MarcoTheme.accentBlue,
                      size: 20,
                    ),
                    onPressed: () {
                      context.read<DeviceBloc>().add(ToggleMuteEvent());
                    },
                  ),
                ),
                const SizedBox(height: 18),

                // 5. Light & Fan Controls
                Row(
                  children: [
                    Expanded(
                      child: ToggleCard(
                        title: "Light",
                        subtitle: "LED & Light Power",
                        icon: Icons.lightbulb_outline,
                        isOn: device.light && device.ledMode != 'off',
                        activeColor: MarcoTheme.accentAmber,
                        onToggle: (val) {
                          context
                              .read<DeviceBloc>()
                              .add(ToggleLightEvent(targetState: val));
                        },
                      ),
                    ),
                    const SizedBox(width: 14),
                    Expanded(
                      child: ToggleCard(
                        title: "Fan",
                        subtitle: "GPIO 3 Relay",
                        icon: Icons.mode_fan_off_outlined,
                        isOn: device.fan,
                        activeColor: MarcoTheme.accentCyan,
                        onToggle: (val) {
                          context
                              .read<DeviceBloc>()
                              .add(ToggleFanEvent(targetState: val));
                        },
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 18),

                // 6. LED Strip RGB & Animation Mode Card
                _buildLedControlCard(context, state),
                const SizedBox(height: 28),
              ],
            ),
          );
        },
      ),
    );
  }

  Widget _buildMusicPlayerCard(BuildContext context, DeviceBlocState state) {
    final device = state.device;

    final stations = [
      {'index': 0, 'name': 'Groove Salad', 'sub': 'Chill'},
      {'index': 1, 'name': 'Lush Vocals', 'sub': 'Lo-Fi'},
      {'index': 2, 'name': 'Secret Agent', 'sub': 'Jazz'},
      {'index': 3, 'name': 'DEF CON', 'sub': 'Synth'},
      {'index': 4, 'name': 'Folk Forward', 'sub': 'Indie'},
    ];

    return Container(
      padding: const EdgeInsets.all(18),
      decoration: BoxDecoration(
        color: MarcoTheme.surfaceCard,
        borderRadius: BorderRadius.circular(22),
        border: Border.all(
          color: device.musicPlaying
              ? MarcoTheme.accentCyan.withOpacity(0.6)
              : MarcoTheme.surfaceBorder,
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          // Header + Playback Controls
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Expanded(
                child: Row(
                  children: [
                    Icon(
                      device.musicPlaying ? Icons.graphic_eq : Icons.speaker_group_outlined,
                      color: MarcoTheme.accentCyan,
                      size: 22,
                    ),
                    const SizedBox(width: 10),
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          const Text(
                            "Wi-Fi Speaker & Radio",
                            style: TextStyle(
                              color: MarcoTheme.textPrimary,
                              fontSize: 16,
                              fontWeight: FontWeight.w600,
                            ),
                          ),
                          Text(
                            device.musicPlaying
                                ? "Now Playing: ${device.musicTitle}"
                                : "Standalone Wi-Fi streams & iPhone songs",
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              color: device.musicPlaying
                                  ? MarcoTheme.accentEmerald
                                  : MarcoTheme.textSecondary,
                              fontSize: 12,
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              Row(
                children: [
                  IconButton(
                    tooltip: "Play / Stop",
                    icon: Icon(
                      device.musicPlaying
                          ? Icons.stop_circle_outlined
                          : Icons.play_circle_fill,
                      color: device.musicPlaying
                          ? MarcoTheme.accentRuby
                          : MarcoTheme.accentCyan,
                      size: 30,
                    ),
                    onPressed: () {
                      if (device.musicPlaying) {
                        context.read<DeviceBloc>().add(StopMusicEvent());
                      } else {
                        context.read<DeviceBloc>().add(
                              PlayMusicPresetEvent(
                                index: device.musicPreset,
                                name: stations[device.musicPreset % stations.length]
                                    ['name'] as String,
                              ),
                            );
                      }
                    },
                  ),
                  IconButton(
                    tooltip: "Next Station",
                    icon: const Icon(Icons.skip_next,
                        color: MarcoTheme.textPrimary, size: 24),
                    onPressed: () {
                      context.read<DeviceBloc>().add(NextMusicStationEvent());
                    },
                  ),
                ],
              ),
            ],
          ),
          const SizedBox(height: 14),

          // Standalone Phone-Free Stations
          const Text(
            "STANDALONE WI-FI STATIONS (PLAYS WITHOUT PHONE)",
            style: TextStyle(
              color: MarcoTheme.textMuted,
              fontSize: 10.5,
              fontWeight: FontWeight.bold,
              letterSpacing: 0.7,
            ),
          ),
          const SizedBox(height: 8),
          SizedBox(
            height: 38,
            child: ListView.separated(
              scrollDirection: Axis.horizontal,
              itemCount: stations.length,
              separatorBuilder: (_, __) => const SizedBox(width: 8),
              itemBuilder: (context, idx) {
                final st = stations[idx];
                final selected =
                    device.musicPlaying && device.musicPreset == st['index'];
                return ActionChip(
                  backgroundColor:
                      selected ? MarcoTheme.accentCyan : MarcoTheme.surface,
                  side: BorderSide(
                    color: selected
                        ? MarcoTheme.accentCyan
                        : MarcoTheme.surfaceBorder,
                  ),
                  avatar: Icon(
                    selected ? Icons.equalizer : Icons.radio,
                    size: 15,
                    color: selected ? Colors.black : MarcoTheme.accentCyan,
                  ),
                  label: Text(
                    "${st['name']} • ${st['sub']}",
                    style: TextStyle(
                      color: selected ? Colors.black : MarcoTheme.textPrimary,
                      fontSize: 12,
                      fontWeight:
                          selected ? FontWeight.bold : FontWeight.normal,
                    ),
                  ),
                  onPressed: () {
                    context.read<DeviceBloc>().add(
                          PlayMusicPresetEvent(
                            index: st['index'] as int,
                            name: st['name'] as String,
                          ),
                        );
                  },
                );
              },
            ),
          ),
          const SizedBox(height: 14),

          // Send Song from iPhone + Custom Stream URL
          Row(
            children: [
              Expanded(
                child: ElevatedButton.icon(
                  style: ElevatedButton.styleFrom(
                    backgroundColor: MarcoTheme.accentBlue.withOpacity(0.18),
                    foregroundColor: MarcoTheme.accentCyan,
                    elevation: 0,
                    padding: const EdgeInsets.symmetric(vertical: 11),
                    side: BorderSide(
                        color: MarcoTheme.accentCyan.withOpacity(0.4)),
                    shape: RoundedRectangleBorder(
                      borderRadius: BorderRadius.circular(14),
                    ),
                  ),
                  icon: const Icon(Icons.upload_file, size: 18),
                  label: const Text(
                    "Send Song (.mp3/.wav)",
                    style: TextStyle(fontSize: 13, fontWeight: FontWeight.w600),
                  ),
                  onPressed: () {
                    context
                        .read<DeviceBloc>()
                        .add(PickAndSendLocalSongEvent());
                  },
                ),
              ),
              const SizedBox(width: 10),
              OutlinedButton.icon(
                style: OutlinedButton.styleFrom(
                  foregroundColor: MarcoTheme.textPrimary,
                  side: const BorderSide(color: MarcoTheme.surfaceBorder),
                  padding:
                      const EdgeInsets.symmetric(vertical: 11, horizontal: 12),
                  shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(14),
                  ),
                ),
                icon: const Icon(Icons.link, size: 18),
                label: const Text("URL", style: TextStyle(fontSize: 13)),
                onPressed: () => _showStreamUrlDialog(context),
              ),
            ],
          ),
        ],
      ),
    );
  }

  void _showStreamUrlDialog(BuildContext context) {
    final urlCtrl = TextEditingController();
    final titleCtrl = TextEditingController(text: "Custom Stream");

    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        backgroundColor: MarcoTheme.surfaceCard,
        title: const Text("Play MP3 / Radio URL"),
        content: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            TextField(
              controller: titleCtrl,
              style: const TextStyle(color: MarcoTheme.textPrimary),
              decoration: const InputDecoration(
                labelText: "Track / Station Name",
                labelStyle: TextStyle(color: MarcoTheme.textSecondary),
              ),
            ),
            const SizedBox(height: 12),
            TextField(
              controller: urlCtrl,
              style: const TextStyle(color: MarcoTheme.textPrimary),
              decoration: const InputDecoration(
                labelText: "Direct .mp3 or .wav Stream URL",
                hintText: "http://...",
                labelStyle: TextStyle(color: MarcoTheme.textSecondary),
              ),
            ),
          ],
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(ctx).pop(),
            child: const Text("Cancel",
                style: TextStyle(color: MarcoTheme.textSecondary)),
          ),
          ElevatedButton(
            style: ElevatedButton.styleFrom(
              backgroundColor: MarcoTheme.accentCyan,
              foregroundColor: Colors.black,
            ),
            onPressed: () {
              final url = urlCtrl.text.trim();
              final title = titleCtrl.text.trim().isEmpty
                  ? "Custom Stream"
                  : titleCtrl.text.trim();
              if (url.isNotEmpty) {
                context
                    .read<DeviceBloc>()
                    .add(PlayCustomUrlEvent(url: url, title: title));
                Navigator.of(ctx).pop();
              }
            },
            child: const Text("Play on Speaker"),
          ),
        ],
      ),
    );
  }

  Widget _buildLedControlCard(BuildContext context, DeviceBlocState state) {
    final device = state.device;
    final currentColor = Color.fromRGBO(device.ledR, device.ledG, device.ledB, 1.0);
    final currentHsv = HSVColor.fromColor(currentColor);
    final modes = ['solid', 'breathing', 'chase', 'rainbow', 'pulse'];

    void updateColorFromOffset(double dx, double width) {
      if (width <= 0) return;
      final t = (dx / width).clamp(0.0, 1.0);
      final picked = HSVColor.fromAHSV(1.0, t * 360.0, 1.0, 1.0).toColor();
      context.read<DeviceBloc>().add(
            SetLedColorEvent(
              r: (picked.r * 255.0).round() & 0xFF,
              g: (picked.g * 255.0).round() & 0xFF,
              b: (picked.b * 255.0).round() & 0xFF,
            ),
          );
    }

    return Container(
      padding: const EdgeInsets.all(18),
      decoration: BoxDecoration(
        color: MarcoTheme.surfaceCard,
        borderRadius: BorderRadius.circular(22),
        border: Border.all(color: MarcoTheme.surfaceBorder),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              const Row(
                children: [
                  Icon(Icons.palette_outlined,
                      color: MarcoTheme.accentCyan, size: 22),
                  SizedBox(width: 10),
                  Text(
                    "LED Strip (~1m on GPIO 10)",
                    style: TextStyle(
                      color: MarcoTheme.textPrimary,
                      fontSize: 16,
                      fontWeight: FontWeight.w600,
                    ),
                  ),
                ],
              ),
              Container(
                width: 24,
                height: 24,
                decoration: BoxDecoration(
                  color: currentColor,
                  shape: BoxShape.circle,
                  border: Border.all(color: Colors.white, width: 2),
                  boxShadow: [
                    BoxShadow(
                      color: currentColor.withOpacity(0.55),
                      blurRadius: 8,
                      spreadRadius: 1,
                    ),
                  ],
                ),
              ),
            ],
          ),
          const SizedBox(height: 16),

          // Smooth Interactive Full-Spectrum Color Palette
          LayoutBuilder(
            builder: (context, constraints) {
              final width = constraints.maxWidth;
              final thumbX = (currentHsv.hue / 360.0).clamp(0.0, 1.0) * width;
              return GestureDetector(
                behavior: HitTestBehavior.opaque,
                onTapDown: (d) => updateColorFromOffset(d.localPosition.dx, width),
                onHorizontalDragStart: (d) =>
                    updateColorFromOffset(d.localPosition.dx, width),
                onHorizontalDragUpdate: (d) =>
                    updateColorFromOffset(d.localPosition.dx, width),
                child: SizedBox(
                  height: 44,
                  width: width,
                  child: Stack(
                    alignment: Alignment.centerLeft,
                    children: [
                      Container(
                        height: 28,
                        width: width,
                        decoration: BoxDecoration(
                          borderRadius: BorderRadius.circular(14),
                          border: Border.all(
                              color: Colors.white.withOpacity(0.18), width: 1),
                          gradient: const LinearGradient(
                            colors: [
                              Color(0xFFFF0000),
                              Color(0xFFFF7F00),
                              Color(0xFFFFFF00),
                              Color(0xFF00FF00),
                              Color(0xFF00FFFF),
                              Color(0xFF0000FF),
                              Color(0xFF8B00FF),
                              Color(0xFFFF00FF),
                              Color(0xFFFF0000),
                            ],
                          ),
                        ),
                      ),
                      Positioned(
                        left: (thumbX - 16).clamp(0.0, width - 32),
                        child: Container(
                          width: 32,
                          height: 32,
                          decoration: BoxDecoration(
                            color: currentColor,
                            shape: BoxShape.circle,
                            border: Border.all(color: Colors.white, width: 3),
                            boxShadow: [
                              BoxShadow(
                                color: Colors.black.withOpacity(0.45),
                                blurRadius: 6,
                                offset: const Offset(0, 2),
                              ),
                            ],
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              );
            },
          ),
          const SizedBox(height: 18),

          Row(
            children: [
              const Icon(Icons.brightness_6,
                  color: MarcoTheme.textSecondary, size: 18),
              const SizedBox(width: 8),
              Expanded(
                child: SliderTheme(
                  data: SliderTheme.of(context).copyWith(
                    activeTrackColor: MarcoTheme.accentCyan,
                    inactiveTrackColor: MarcoTheme.surfaceBorder,
                    thumbColor: Colors.white,
                    trackHeight: 4,
                  ),
                  child: Slider(
                    value: (device.ledBrightness / 255.0) * 100.0,
                    min: 0,
                    max: 100,
                    onChanged: (val) {
                      final scaled = ((val / 100.0) * 255).toInt();
                      context
                          .read<DeviceBloc>()
                          .add(SetLedBrightnessEvent(scaled));
                    },
                  ),
                ),
              ),
              Text(
                "${((device.ledBrightness / 255.0) * 100).toInt()}%",
                style: const TextStyle(
                    color: MarcoTheme.textSecondary, fontSize: 12),
              ),
            ],
          ),
          const SizedBox(height: 12),

          Wrap(
            spacing: 8,
            children: modes.map((m) {
              final isCurrent = device.ledMode.toLowerCase() == m;
              return ChoiceChip(
                label: Text(
                  m[0].toUpperCase() + m.substring(1),
                  style: TextStyle(
                    color: isCurrent ? Colors.black : MarcoTheme.textSecondary,
                    fontSize: 12,
                    fontWeight:
                        isCurrent ? FontWeight.bold : FontWeight.normal,
                  ),
                ),
                selected: isCurrent,
                selectedColor: MarcoTheme.accentCyan,
                backgroundColor: MarcoTheme.surface,
                onSelected: (selected) {
                  if (selected) {
                    context.read<DeviceBloc>().add(SetLedModeEvent(m));
                  }
                },
              );
            }).toList(),
          ),
        ],
      ),
    );
  }
}
