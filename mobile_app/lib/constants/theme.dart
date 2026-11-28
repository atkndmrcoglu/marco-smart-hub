import 'package:flutter/material.dart';

class MarcoTheme {
  // Deep midnight obsidian background
  static const Color background = Color(0xFF090D14);
  static const Color surface = Color(0xFF131924);
  static const Color surfaceCard = Color(0xFF1A2232);
  static const Color surfaceBorder = Color(0xFF2A364F);

  // Vibrant HomePod-style accents
  static const Color accentCyan = Color(0xFF00F2FE);
  static const Color accentBlue = Color(0xFF4FACFE);
  static const Color accentAmber = Color(0xFFFFB347);
  static const Color accentEmerald = Color(0xFF00E676);
  static const Color accentRuby = Color(0xFFFF3366);
  static const Color accentViolet = Color(0xFF8A2BE2);

  // Text colors
  static const Color textPrimary = Color(0xFFF0F4FC);
  static const Color textSecondary = Color(0xFF8E9BB5);
  static const Color textMuted = Color(0xFF56627A);

  static ThemeData get darkTheme {
    return ThemeData(
      brightness: Brightness.dark,
      scaffoldBackgroundColor: background,
      primaryColor: accentCyan,
      cardColor: surfaceCard,
      colorScheme: const ColorScheme.dark(
        primary: accentCyan,
        secondary: accentBlue,
        surface: surface,
        error: accentRuby,
        onPrimary: Colors.black,
        onSurface: textPrimary,
      ),
      appBarTheme: const AppBarTheme(
        backgroundColor: Colors.transparent,
        elevation: 0,
        centerTitle: true,
        titleTextStyle: TextStyle(
          color: textPrimary,
          fontSize: 18,
          fontWeight: FontWeight.w600,
          letterSpacing: 0.5,
        ),
        iconTheme: IconThemeData(color: textPrimary),
      ),
      sliderTheme: SliderThemeData(
        activeTrackColor: accentCyan,
        inactiveTrackColor: surfaceBorder,
        thumbColor: Colors.white,
        overlayColor: accentCyan.withOpacity(0.2),
        trackHeight: 6,
      ),
    );
  }
}
