import 'dart:math';
import 'package:flutter/material.dart';
import '../constants/theme.dart';

class StatusOrb extends StatefulWidget {
  final String visualState;
  final double size;

  const StatusOrb({
    super.key,
    required this.visualState,
    this.size = 180,
  });

  @override
  State<StatusOrb> createState() => _StatusOrbState();
}

class _StatusOrbState extends State<StatusOrb> with SingleTickerProviderStateMixin {
  late AnimationController _controller;

  @override
  void initState() {
    super.initState();
    _controller = AnimationController(
      vsync: this,
      duration: const Duration(seconds: 4),
    )..repeat();
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  List<Color> _getGradientColors() {
    switch (widget.visualState) {
      case 'ble_pairing':
        return [
          MarcoTheme.accentViolet,
          MarcoTheme.accentBlue,
          const Color(0xFF1E3C72),
        ];
      case 'wake_word':
        return [
          MarcoTheme.accentCyan,
          const Color(0xFF0072FF),
          const Color(0xFF00F2FE),
        ];
      case 'processing':
        return [
          MarcoTheme.accentAmber,
          const Color(0xFFFF5E62),
          const Color(0xFFFFB347),
        ];
      case 'success':
        return [
          MarcoTheme.accentEmerald,
          const Color(0xFF11998E),
          const Color(0xFF38EF7D),
        ];
      case 'error':
        return [
          MarcoTheme.accentRuby,
          const Color(0xFFFF416C),
          const Color(0xFFFF4B2B),
        ];
      case 'idle_listening':
      default:
        return [
          MarcoTheme.accentCyan.withOpacity(0.8),
          const Color(0xFF0052D4),
          const Color(0xFF4364F7),
        ];
    }
  }

  @override
  Widget build(BuildContext context) {
    final colors = _getGradientColors();

    return AnimatedBuilder(
      animation: _controller,
      builder: (context, child) {
        final angle = _controller.value * 2 * pi;
        final pulse = sin(_controller.value * 2 * pi);

        return SizedBox(
          width: widget.size,
          height: widget.size,
          child: Stack(
            alignment: Alignment.center,
            children: [
              // Outer Ambient Glow
              Container(
                width: widget.size * (0.9 + 0.1 * pulse),
                height: widget.size * (0.9 + 0.1 * pulse),
                decoration: BoxDecoration(
                  shape: BoxShape.circle,
                  boxShadow: [
                    BoxShadow(
                      color: colors[0].withOpacity(0.35),
                      blurRadius: 40,
                      spreadRadius: 10,
                    ),
                    BoxShadow(
                      color: colors[1].withOpacity(0.25),
                      blurRadius: 60,
                      spreadRadius: 5,
                    ),
                  ],
                ),
              ),

              // Rotating Gradient Sphere (HomePod top mesh style)
              Transform.rotate(
                angle: (widget.visualState == 'wake_word') ? angle * 2.5 : angle * 0.5,
                child: Container(
                  width: widget.size * 0.82,
                  height: widget.size * 0.82,
                  decoration: BoxDecoration(
                    shape: BoxShape.circle,
                    gradient: SweepGradient(
                      colors: colors,
                      stops: const [0.0, 0.5, 1.0],
                    ),
                  ),
                ),
              ),

              // Glassmorphic Inner Core
              Container(
                width: widget.size * 0.72,
                height: widget.size * 0.72,
                decoration: BoxDecoration(
                  shape: BoxShape.circle,
                  gradient: RadialGradient(
                    colors: [
                      Colors.white.withOpacity(0.35),
                      Colors.black.withOpacity(0.7),
                      Colors.black.withOpacity(0.9),
                    ],
                    stops: const [0.0, 0.6, 1.0],
                  ),
                  border: Border.all(
                    color: Colors.white.withOpacity(0.2),
                    width: 1.5,
                  ),
                ),
                child: Icon(
                  widget.visualState == 'ble_pairing'
                      ? Icons.bluetooth_searching
                      : widget.visualState == 'wake_word'
                          ? Icons.mic
                          : widget.visualState == 'processing'
                              ? Icons.bubble_chart
                              : widget.visualState == 'success'
                                  ? Icons.check_circle_outline
                                  : widget.visualState == 'error'
                                      ? Icons.error_outline
                                      : Icons.graphic_eq,
                  color: Colors.white.withOpacity(0.85),
                  size: widget.size * 0.28,
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}
