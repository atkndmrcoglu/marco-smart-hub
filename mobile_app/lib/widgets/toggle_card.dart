import 'package:flutter/material.dart';
import '../constants/theme.dart';

class ToggleCard extends StatelessWidget {
  final String title;
  final String subtitle;
  final IconData icon;
  final bool isOn;
  final Color activeColor;
  final ValueChanged<bool> onToggle;

  const ToggleCard({
    super.key,
    required this.title,
    required this.subtitle,
    required this.icon,
    required this.isOn,
    this.activeColor = MarcoTheme.accentCyan,
    required this.onToggle,
  });

  @override
  Widget build(BuildContext context) {
    return GestureDetector(
      onTap: () => onToggle(!isOn),
      child: AnimatedContainer(
        duration: const Duration(milliseconds: 250),
        curve: Curves.easeInOut,
        padding: const EdgeInsets.all(18),
        decoration: BoxDecoration(
          color: isOn ? MarcoTheme.surfaceCard : MarcoTheme.surface,
          borderRadius: BorderRadius.circular(22),
          border: Border.all(
            color: isOn ? activeColor.withOpacity(0.7) : MarcoTheme.surfaceBorder,
            width: isOn ? 1.8 : 1.0,
          ),
          boxShadow: isOn
              ? [
                  BoxShadow(
                    color: activeColor.withOpacity(0.25),
                    blurRadius: 18,
                    offset: const Offset(0, 6),
                  )
                ]
              : [],
        ),
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          mainAxisAlignment: MainAxisAlignment.spaceBetween,
          children: [
            Row(
              mainAxisAlignment: MainAxisAlignment.spaceBetween,
              children: [
                AnimatedContainer(
                  duration: const Duration(milliseconds: 250),
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: isOn ? activeColor.withOpacity(0.2) : Colors.white10,
                    shape: BoxShape.circle,
                  ),
                  child: Icon(
                    icon,
                    color: isOn ? activeColor : MarcoTheme.textSecondary,
                    size: 26,
                  ),
                ),
                Switch.adaptive(
                  value: isOn,
                  activeColor: activeColor,
                  activeTrackColor: activeColor.withOpacity(0.4),
                  inactiveThumbColor: MarcoTheme.textMuted,
                  inactiveTrackColor: MarcoTheme.surfaceBorder,
                  onChanged: onToggle,
                ),
              ],
            ),
            const SizedBox(height: 12),
            Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  title,
                  style: const TextStyle(
                    color: MarcoTheme.textPrimary,
                    fontSize: 17,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                const SizedBox(height: 4),
                Text(
                  isOn ? "Active • ON" : "Off",
                  style: TextStyle(
                    color: isOn ? activeColor : MarcoTheme.textSecondary,
                    fontSize: 13,
                    fontWeight: FontWeight.w500,
                  ),
                ),
              ],
            )
          ],
        ),
      ),
    );
  }
}
