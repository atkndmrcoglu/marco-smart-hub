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
                padding: const EdgeInsets.only(right: 12.0),
                child: ConnectionBadge(
                  medium: state.connectionMedium,
                  ip: state.device.ip,
                  rssi: state.device.rssi,
                  onTap: () {
                    Navigator.of(context).push(
                      MaterialPageRoute(builder: (_) => const ProvisioningScreen()),
                    );
                  },
                ),
              );
            },
          ),
          IconButton(
            icon: const Icon(Icons.settings_outlined, color: MarcoTheme.textPrimary),
            onPressed: () {
              Navigator.of(context).push(
                MaterialPageRoute(builder: (_) => const SettingsScreen()),
              );
            },
          ),
        ],
      ),
      body: BlocBuilder<DeviceBloc, DeviceBlocState>(
        builder: (context, state) {
          final device = state.device;

          return SingleChildScrollView(
            physics: const BouncingScrollPhysics(),
            padding: const EdgeInsets.symmetric(horizontal: 20.0, vertical: 12.0),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.center,
              children: [
                const SizedBox(height: 8),

                // 1. HomePod Mini Status Orb
                StatusOrb(
                  visualState: device.visualState,
                  size: 190,
                ),
                const SizedBox(height: 18),

                // 2. Voice Activity Banner
                Container(
                  padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
                  decoration: BoxDecoration(
                    color: MarcoTheme.surfaceCard,
                    borderRadius: BorderRadius.circular(20),
                    border: Border.all(color: MarcoTheme.surfaceBorder),
                  ),
                  child: Row(
                    mainAxisSize: MainAxisSize.min,
                    children: [
                      const Icon(Icons.mic, color: MarcoTheme.accentCyan, size: 16),
                      const SizedBox(width: 8),
                      Text(
                        device.voiceFeedback.isNotEmpty
                            ? device.voiceFeedback
                            : "\"Hey Marco...\"",
                        style: const TextStyle(
                          color: MarcoTheme.textPrimary,
                          fontSize: 13,
                          fontWeight: FontWeight.w500,
                        ),
                      ),
                    ],
                  ),
                ),
                const SizedBox(height: 26),

                // 3. Light & Fan Controls
                Row(
                  children: [
                    Expanded(
                      child: ToggleCard(
                        title: "Light",
                        subtitle: "GPIO 2 Relay",
                        icon: Icons.lightbulb_outline,
                        isOn: device.light,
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
                const SizedBox(height: 20),

                // 4. LED Strip RGB & Animation Mode Card
                _buildLedControlCard(context, state),
                const SizedBox(height: 20),

                // 5. Dual MAX98357A Volume Control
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
                      color: device.muted ? MarcoTheme.accentRuby : MarcoTheme.accentBlue,
                      size: 20,
                    ),
                    onPressed: () {
                      context.read<DeviceBloc>().add(ToggleMuteEvent());
                    },
                  ),
                ),
                const SizedBox(height: 28),
              ],
            ),
          );
        },
      ),
    );
  }

  Widget _buildLedControlCard(BuildContext context, DeviceBlocState state) {
    final device = state.device;

    final presetColors = [
      {'name': 'Cyan', 'color': const Color(0xFF00F2FE), 'r': 0, 'g': 242, 'b': 254},
      {'name': 'Blue', 'color': const Color(0xFF0072FF), 'r': 0, 'g': 100, 'b': 255},
      {'name': 'Amber', 'color': const Color(0xFFFFB347), 'r': 255, 'g': 179, 'b': 71},
      {'name': 'Emerald', 'color': const Color(0xFF00E676), 'r': 0, 'g': 255, 'b': 60},
      {'name': 'Purple', 'color': const Color(0xFF9300D3), 'r': 147, 'g': 0, 'b': 211},
      {'name': 'Red', 'color': const Color(0xFFFF3366), 'r': 255, 'g': 0, 'b': 0},
      {'name': 'Warm White', 'color': const Color(0xFFFFE6B4), 'r': 255, 'g': 230, 'b': 180},
    ];

    final modes = ['solid', 'breathing', 'chase', 'rainbow', 'pulse', 'off'];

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
                  Icon(Icons.palette_outlined, color: MarcoTheme.accentCyan, size: 22),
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
                width: 22,
                height: 22,
                decoration: BoxDecoration(
                  color: Color.fromRGBO(device.ledR, device.ledG, device.ledB, 1.0),
                  shape: BoxShape.circle,
                  border: Border.all(color: Colors.white, width: 2),
                ),
              ),
            ],
          ),
          const SizedBox(height: 16),

          // Color Palette Swatches
          SizedBox(
            height: 42,
            child: ListView.separated(
              scrollDirection: Axis.horizontal,
              itemCount: presetColors.length,
              separatorBuilder: (_, __) => const SizedBox(width: 12),
              itemBuilder: (context, idx) {
                final p = presetColors[idx];
                final col = p['color'] as Color;
                final isSelected = (device.ledR == p['r'] &&
                    device.ledG == p['g'] &&
                    device.ledB == p['b']);

                return GestureDetector(
                  onTap: () {
                    context.read<DeviceBloc>().add(
                          SetLedColorEvent(
                            r: p['r'] as int,
                            g: p['g'] as int,
                            b: p['b'] as int,
                          ),
                        );
                  },
                  child: Container(
                    width: 40,
                    height: 40,
                    decoration: BoxDecoration(
                      color: col,
                      shape: BoxShape.circle,
                      border: Border.all(
                        color: isSelected ? Colors.white : Colors.transparent,
                        width: isSelected ? 3 : 1,
                      ),
                      boxShadow: isSelected
                          ? [
                              BoxShadow(
                                color: col.withOpacity(0.6),
                                blurRadius: 10,
                                spreadRadius: 2,
                              )
                            ]
                          : [],
                    ),
                  ),
                );
              },
            ),
          ),
          const SizedBox(height: 18),

          // Brightness Slider
          Row(
            children: [
              const Icon(Icons.brightness_6, color: MarcoTheme.textSecondary, size: 18),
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
                style: const TextStyle(color: MarcoTheme.textSecondary, fontSize: 12),
              ),
            ],
          ),
          const SizedBox(height: 12),

          // Animation Mode Selector Chips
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
                    fontWeight: isCurrent ? FontWeight.bold : FontWeight.normal,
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
