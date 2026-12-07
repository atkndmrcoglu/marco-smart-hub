#include "led_controller.h"

LedController& LedController::getInstance() {
    static LedController instance;
    return instance;
}

LedController::LedController()
    : _taskHandle(nullptr), _globalBrightness(LED_DEFAULT_BRIGHTNESS) {}

void LedController::init() {
    FastLED.addLeds<WS2812B, PIN_WS2812B_DIN, LED_COLOR_ORDER>(_leds, LED_COUNT);
    
    // USB-C Power Limiting: Prevents excessive current draw and brownouts
    FastLED.setMaxPowerInVoltsAndMilliamps(5, LED_MAX_CURRENT_MA);
    FastLED.setBrightness(_globalBrightness);
    FastLED.clear(true);
    
    log_i("LedController initialized on GPIO %d with %d LEDs (1m strip, safe cap: %d mA)",
          PIN_WS2812B_DIN, LED_COUNT, LED_MAX_CURRENT_MA);
}

void LedController::startTask() {
    xTaskCreate(
        ledTaskWrapper,
        "LedTask",
        TASK_STACK_LED,
        this,
        TASK_PRIO_LED,
        &_taskHandle
    );
}

void LedController::ledTaskWrapper(void* param) {
    static_cast<LedController*>(param)->runLedLoop();
}

void LedController::triggerVisualState(VisualState state, uint32_t durationMs) {
    DeviceState::getInstance().setVisualState(state, durationMs);
}

void LedController::setCustomColor(uint8_t r, uint8_t g, uint8_t b) {
    DeviceState::getInstance().setLedColor(r, g, b);
}

void LedController::setBrightness(uint8_t brightness) {
    _globalBrightness = brightness;
    FastLED.setBrightness(brightness);
}

void LedController::setMode(LedAnimationMode mode) {
    DeviceState::getInstance().setLedMode(mode);
}

void LedController::setHexColor(const String& hex) {
    String cleanHex = hex;
    if (cleanHex.startsWith("#")) cleanHex = cleanHex.substring(1);
    long number = strtol(cleanHex.c_str(), nullptr, 16);
    uint8_t r = (number >> 16) & 0xFF;
    uint8_t g = (number >> 8) & 0xFF;
    uint8_t b = number & 0xFF;
    setCustomColor(r, g, b);
}

void LedController::runLedLoop() {
    uint32_t frame = 0;
    while (true) {
        auto& state = DeviceState::getInstance();
        VisualState currentVisual = state.getVisualState();
        _globalBrightness = state.getLedBrightness();
        FastLED.setBrightness(_globalBrightness);

        switch (currentVisual) {
            case VisualState::BLE_PAIRING:
                renderBlePairing(frame);
                break;
            case VisualState::IDLE_LISTENING:
                renderIdleBreathing(frame);
                break;
            case VisualState::WAKE_WORD_DETECTED:
                renderWakeWordChase(frame);
                break;
            case VisualState::PROCESSING_COMMAND:
                renderProcessingSweep(frame);
                break;
            case VisualState::SIRI_SPEAKING:
                renderSiriSpeaking(frame);
                break;
            case VisualState::COMMAND_EXECUTED:
                renderCommandExecuted(frame);
                break;
            case VisualState::ERROR_UNRECOGNIZED:
                renderErrorAlert(frame);
                break;
            case VisualState::CUSTOM_COLOR:
            default:
                renderCustom(frame);
                break;
        }

        FastLED.show();
        frame++;
        vTaskDelay(pdMS_TO_TICKS(20)); // Smooth ~50 FPS non-blocking execution
    }
}

// 1. BLE Pairing Mode: Smooth breathing/pulsing violet-blue dual-wave propagating across the ~1m strip
void LedController::renderBlePairing(uint32_t frame) {
    CRGB violet = CRGB(138, 43, 226);
    CRGB royalBlue = CRGB(30, 144, 255);

    float globalPulse = (sinf((float)frame * 0.04f) + 1.0f) * 0.5f; // 0.0 to 1.0
    float waveOffset = (float)frame * 0.06f;

    for (int i = 0; i < LED_COUNT; i++) {
        float posNorm = (float)i / LED_COUNT;
        float wave = sinf(posNorm * 6.28318f * 2.0f + waveOffset);
        float blendRatio = (wave + 1.0f) * 0.5f;

        CRGB blended = blend(violet, royalBlue, (uint8_t)(blendRatio * 255));
        float intensity = 0.3f + 0.7f * globalPulse;

        _leds[i] = CRGB(
            (uint8_t)(blended.r * intensity),
            (uint8_t)(blended.g * intensity),
            (uint8_t)(blended.b * intensity)
        );
    }
}

// 2. Idle / Standby Listening: Respect user mode, or subtle low-power breathing glow
void LedController::renderIdleBreathing(uint32_t frame) {
    auto& state = DeviceState::getInstance();
    if (state.getLedMode() == LedAnimationMode::OFF) {
        FastLED.clear();
        return;
    }
    if (state.getLedMode() != LedAnimationMode::BREATHE) {
        renderCustom(frame);
        return;
    }

    uint8_t r, g, b;
    state.getLedColor(r, g, b);

    // Gentle low-energy sinusoidal breathing
    float breathe = (sinf((float)frame * 0.035f) + 1.0f) * 0.5f;
    float intensity = 0.12f + 0.38f * breathe; // Soft ambient glow, low power

    for (int i = 0; i < LED_COUNT; i++) {
        // Subtle spatial ripple along the 1m strip
        float spatialMod = 0.85f + 0.15f * sinf((float)i / LED_COUNT * 6.28f);
        _leds[i] = CRGB(
            (uint8_t)(r * intensity * spatialMod),
            (uint8_t)(g * intensity * spatialMod),
            (uint8_t)(b * intensity * spatialMod)
        );
    }
}

// 3. Wake Word Detected ("Hey Marco"): Fast clockwise/counter-clockwise chase/pulse across strip in cyan/blue
void LedController::renderWakeWordChase(uint32_t frame) {
    CRGB cyan = CRGB(0, 242, 254);
    CRGB electricBlue = CRGB(79, 172, 254);

    FastLED.clear();

    // Fast comet heads moving along the 1m strip
    int speed = 3;
    int head1 = (frame * speed) % LED_COUNT;
    int head2 = (head1 + LED_COUNT / 2) % LED_COUNT; // Dual opposing heads

    int trail = LED_COUNT / 4; // Long graceful tail for 1m strip

    for (int i = 0; i < LED_COUNT; i++) {
        // Distance from head 1
        int dist1 = (head1 - i + LED_COUNT) % LED_COUNT;
        int dist2 = (head2 - i + LED_COUNT) % LED_COUNT;
        int dist = (dist1 < dist2) ? dist1 : dist2;

        if (dist < trail) {
            float falloff = 1.0f - ((float)dist / trail);
            falloff = falloff * falloff; // Quadratic smooth falloff
            CRGB color = blend(electricBlue, cyan, (uint8_t)(falloff * 255));
            _leds[i] = CRGB(
                (uint8_t)(color.r * falloff),
                (uint8_t)(color.g * falloff),
                (uint8_t)(color.b * falloff)
            );
        }
    }
}

// 4. Listening / Processing English Command: Smooth breathing amber/white sweep oscillating along the strip
void LedController::renderProcessingSweep(uint32_t frame) {
    CRGB amber = CRGB(255, 179, 71);
    CRGB softWhite = CRGB(255, 248, 230);

    // Bidirectional radar sweep oscillating along the 1m strip
    float centerPos = (sinf((float)frame * 0.08f) + 1.0f) * 0.5f * (LED_COUNT - 1);
    float pulse = (sinf((float)frame * 0.15f) + 1.0f) * 0.5f;

    for (int i = 0; i < LED_COUNT; i++) {
        float dist = fabsf((float)i - centerPos);
        float width = LED_COUNT * 0.25f;
        float factor = 0.0f;

        if (dist < width) {
            factor = 1.0f - (dist / width);
            factor = factor * factor;
        }

        float brightness = 0.25f + 0.75f * (factor * (0.6f + 0.4f * pulse));
        CRGB blended = blend(amber, softWhite, (uint8_t)(pulse * 255));

        _leds[i] = CRGB(
            (uint8_t)(blended.r * brightness),
            (uint8_t)(blended.g * brightness),
            (uint8_t)(blended.b * brightness)
        );
    }
}

// 5. Siri Speaking: Flowing Apple HomePod multi-color Siri aurora (cyan, magenta, blue, emerald)
void LedController::renderSiriSpeaking(uint32_t frame) {
    float wavePulse = 0.55f + 0.45f * sinf((float)frame * 0.18f);
    for (int i = 0; i < LED_COUNT; i++) {
        uint8_t hue = (uint8_t)((i * 256 / LED_COUNT) + frame * 4);
        // Restrict hue band around Siri aqua-blue-violet-pink spectrum (128..245)
        uint8_t siriHue = 128 + (sin8(hue) * 115 / 255);
        CRGB col = CHSV(siriHue, 230, (uint8_t)(255 * wavePulse));
        _leds[i] = col;
    }
}

// 6. Command Success: Emerald green confirmation wave radiating outward from center
void LedController::renderCommandExecuted(uint32_t frame) {
    (void)frame;
    for (int i = 0; i < LED_COUNT; i++) {
        _leds[i] = CRGB(0, 255, 128); // Vibrant emerald green
    }
}

// 6. Error / Unrecognized Speech: Brief ruby red alert pulse
void LedController::renderErrorAlert(uint32_t frame) {
    (void)frame;
    for (int i = 0; i < LED_COUNT; i++) {
        _leds[i] = CRGB(255, 25, 60); // Vibrant ruby warning red
    }
}

// Custom / App / Voice Animation Modes
void LedController::renderCustom(uint32_t frame) {
    auto& state = DeviceState::getInstance();
    uint8_t r, g, b;
    state.getLedColor(r, g, b);
    CRGB baseColor = CRGB(r, g, b);

    switch (state.getLedMode()) {
        case LedAnimationMode::SOLID:
            for (int i = 0; i < LED_COUNT; i++) _leds[i] = baseColor;
            break;

        case LedAnimationMode::BREATHE: {
            float breathe = (sinf((float)frame * 0.05f) + 1.0f) * 0.5f;
            for (int i = 0; i < LED_COUNT; i++) {
                _leds[i] = CRGB(
                    (uint8_t)(r * breathe),
                    (uint8_t)(g * breathe),
                    (uint8_t)(b * breathe)
                );
            }
            break;
        }

        case LedAnimationMode::CHASE: {
            renderChaseEffect(frame, baseColor, LED_COUNT / 5, 2);
            break;
        }

        case LedAnimationMode::RAINBOW: {
            // Full-spectrum 7-color rainbow (Red, Orange, Yellow, Green, Cyan, Blue, Violet)
            uint8_t baseHue = (frame * 2) & 0xFF;
            fill_rainbow(_leds, LED_COUNT, baseHue, 256 / LED_COUNT);
            break;
        }

        case LedAnimationMode::PULSE: {
            float pulse = (sinf((float)frame * 0.16f) + 1.0f) * 0.5f;
            for (int i = 0; i < LED_COUNT; i++) {
                _leds[i] = CRGB(
                    (uint8_t)(r * pulse),
                    (uint8_t)(g * pulse),
                    (uint8_t)(b * pulse)
                );
            }
            break;
        }

        case LedAnimationMode::OFF:
        default:
            FastLED.clear();
            break;
    }
}

// Comet Chase Effect helper
void LedController::renderChaseEffect(uint32_t frame, CRGB color, uint8_t trailLength, int speed) {
    FastLED.clear();
    int head = (frame * speed) % LED_COUNT;

    for (int i = 0; i < LED_COUNT; i++) {
        int dist = (head - i + LED_COUNT) % LED_COUNT;
        if (dist < trailLength) {
            float falloff = 1.0f - ((float)dist / trailLength);
            _leds[i] = CRGB(
                (uint8_t)(color.r * falloff),
                (uint8_t)(color.g * falloff),
                (uint8_t)(color.b * falloff)
            );
        }
    }
}
