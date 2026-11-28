import 'package:flutter/material.dart';
import 'package:flutter_bloc/flutter_bloc.dart';
import '../blocs/device/device_bloc.dart';
import '../blocs/device/device_event.dart';
import '../blocs/device/device_state.dart';
import '../constants/theme.dart';
import 'provisioning_screen.dart';

class SettingsScreen extends StatelessWidget {
  const SettingsScreen({super.key});

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      backgroundColor: MarcoTheme.background,
      appBar: AppBar(
        title: const Text("Device Settings"),
      ),
      body: BlocBuilder<DeviceBloc, DeviceBlocState>(
        builder: (context, state) {
          final device = state.device;

          return ListView(
            padding: const EdgeInsets.symmetric(horizontal: 20, vertical: 16),
            children: [
              // System Info Tile
              _buildSectionHeader("SYSTEM INFORMATION"),
              Container(
                decoration: BoxDecoration(
                  color: MarcoTheme.surfaceCard,
                  borderRadius: BorderRadius.circular(18),
                  border: Border.all(color: MarcoTheme.surfaceBorder),
                ),
                child: Column(
                  children: [
                    _buildInfoRow("Device Model", "Marco Smart Hub"),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    _buildInfoRow("Microcontroller", "ESP32-C6 (RISC-V 160MHz)"),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    _buildInfoRow("Firmware Version", "v${device.fwVersion}"),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    _buildInfoRow("IP Address", device.ip),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    _buildInfoRow("Wi-Fi SSID", device.ssid.isNotEmpty ? device.ssid : "Not connected"),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    _buildInfoRow("Signal (RSSI)", "${device.rssi} dBm"),
                  ],
                ),
              ),
              const SizedBox(height: 28),

              // Diagnostics & Testing
              _buildSectionHeader("DIAGNOSTICS & VERIFICATION"),
              Container(
                decoration: BoxDecoration(
                  color: MarcoTheme.surfaceCard,
                  borderRadius: BorderRadius.circular(18),
                  border: Border.all(color: MarcoTheme.surfaceBorder),
                ),
                child: Column(
                  children: [
                    ListTile(
                      leading: const Icon(Icons.speed, color: MarcoTheme.accentCyan),
                      title: const Text("Run Hardware Self-Test"),
                      subtitle: const Text("Sequentially test LEDs, Chimes, and Relays"),
                      trailing: const Icon(Icons.arrow_forward_ios, size: 14, color: MarcoTheme.textMuted),
                      onTap: () {
                        context.read<DeviceBloc>().add(TriggerHardwareSelfTestEvent());
                        ScaffoldMessenger.of(context).showSnackBar(
                          const SnackBar(
                            content: Text("Hardware self-test initiated on Marco Hub"),
                            backgroundColor: MarcoTheme.accentCyan,
                          ),
                        );
                      },
                    ),
                    const Divider(color: MarcoTheme.surfaceBorder, height: 1),
                    ListTile(
                      leading: const Icon(Icons.wifi_find, color: MarcoTheme.accentBlue),
                      title: const Text("Re-Configure Wi-Fi"),
                      subtitle: const Text("Launch BLE Onboarding Wizard"),
                      trailing: const Icon(Icons.arrow_forward_ios, size: 14, color: MarcoTheme.textMuted),
                      onTap: () {
                        Navigator.of(context).push(
                          MaterialPageRoute(builder: (_) => const ProvisioningScreen()),
                        );
                      },
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 28),

              // Danger Zone / Factory Reset
              _buildSectionHeader("DANGER ZONE"),
              Container(
                decoration: BoxDecoration(
                  color: MarcoTheme.surfaceCard,
                  borderRadius: BorderRadius.circular(18),
                  border: Border.all(color: MarcoTheme.accentRuby.withOpacity(0.3)),
                ),
                child: ListTile(
                  leading: const Icon(Icons.delete_forever, color: MarcoTheme.accentRuby),
                  title: const Text(
                    "Factory Reset Hub",
                    style: TextStyle(color: MarcoTheme.accentRuby, fontWeight: FontWeight.bold),
                  ),
                  subtitle: const Text("Clear NVS credentials and reboot into BLE pairing"),
                  onTap: () => _showResetDialog(context),
                ),
              ),
            ],
          );
        },
      ),
    );
  }

  Widget _buildSectionHeader(String title) {
    return Padding(
      padding: const EdgeInsets.only(left: 4, bottom: 8),
      child: Text(
        title,
        style: const TextStyle(
          color: MarcoTheme.textSecondary,
          fontSize: 12,
          fontWeight: FontWeight.bold,
          letterSpacing: 1.0,
        ),
      ),
    );
  }

  Widget _buildInfoRow(String label, String value) {
    return Padding(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 14),
      child: Row(
        mainAxisAlignment: MainAxisAlignment.spaceBetween,
        children: [
          Text(label, style: const TextStyle(color: MarcoTheme.textSecondary, fontSize: 14)),
          Text(
            value,
            style: const TextStyle(
              color: MarcoTheme.textPrimary,
              fontSize: 14,
              fontWeight: FontWeight.w600,
            ),
          ),
        ],
      ),
    );
  }

  void _showResetDialog(BuildContext context) {
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        backgroundColor: MarcoTheme.surfaceCard,
        title: const Text("Factory Reset Hub?"),
        content: const Text(
          "This will clear all saved Wi-Fi credentials and device preferences from NVS. The hub will immediately restart in BLE setup mode.",
          style: TextStyle(color: MarcoTheme.textSecondary),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.of(ctx).pop(),
            child: const Text("Cancel", style: TextStyle(color: MarcoTheme.textSecondary)),
          ),
          ElevatedButton(
            style: ElevatedButton.styleFrom(backgroundColor: MarcoTheme.accentRuby),
            onPressed: () {
              Navigator.of(ctx).pop();
              context.read<DeviceBloc>().add(FactoryResetDeviceEvent());
              Navigator.of(context).pushReplacement(
                MaterialPageRoute(builder: (_) => const ProvisioningScreen()),
              );
            },
            child: const Text("Reset", style: TextStyle(color: Colors.white)),
          ),
        ],
      ),
    );
  }
}
