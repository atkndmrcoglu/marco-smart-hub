#include "voice_pipeline.h"
#include "audio_in.h"
#include "audio_out.h"
#include "airplay_receiver.h"
#include "device_state.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include <math.h>

static Preferences aiPrefs;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static String urlEncode(const String& str) {
    String out;
    char hex[4];
    for (size_t i = 0; i < str.length(); i++) {
        unsigned char c = (unsigned char)str[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += (char)c;
        } else {
            snprintf(hex, sizeof(hex), "%%%02X", c);
            out += hex;
        }
    }
    return out;
}

static bool hasWord(const String& text, const char* word) {
    String padded = " " + text + " ";
    String w = String(" ") + word + " ";
    return padded.indexOf(w) >= 0;
}

static int extractNumber(const String& s, int fallback) {
    for (size_t i = 0; i < s.length(); i++) {
        if (isdigit((unsigned char)s[i])) {
            int v = 0;
            while (i < s.length() && isdigit((unsigned char)s[i])) {
                v = v * 10 + (s[i] - '0');
                i++;
            }
            return v;
        }
    }
    const char* words[] = {"ten", "twenty", "thirty", "forty", "fifty",
                           "sixty", "seventy", "eighty", "ninety", "hundred"};
    for (int w = 9; w >= 0; w--) {
        if (hasWord(s, words[w])) return (w + 1) * 10;
    }
    return fallback;
}

// ---------------------------------------------------------------------------
VoicePipeline& VoicePipeline::getInstance() {
    static VoicePipeline instance;
    return instance;
}

VoicePipeline::VoicePipeline()
    : _taskHandle(nullptr), _hasPending(false), _noKeyHintShown(false) {
    _queueMutex = xSemaphoreCreateMutex();
}

void VoicePipeline::init() {
    aiPrefs.begin(NVS_NAMESPACE_CONFIG, true);
    if (aiPrefs.isKey(NVS_KEY_AI_API_KEY)) {
        _apiKey = aiPrefs.getString(NVS_KEY_AI_API_KEY, "");
    }
    aiPrefs.end();
    log_i("Siri voice assistant ready (AI key %s)", hasApiKey() ? "configured" : "not set");
}

void VoicePipeline::setApiKey(const String& key) {
    _apiKey = key;
    _apiKey.trim();
    aiPrefs.begin(NVS_NAMESPACE_CONFIG, false);
    aiPrefs.putString(NVS_KEY_AI_API_KEY, _apiKey);
    aiPrefs.end();
    _noKeyHintShown = false;
    log_i("AI key %s", hasApiKey() ? "saved" : "cleared");
}

void VoicePipeline::startTask() {
    xTaskCreate(voiceTaskWrapper, "VoiceTask", TASK_STACK_VOICE_PIPELINE, this,
                TASK_PRIO_VOICE_PIPELINE, &_taskHandle);
}

void VoicePipeline::voiceTaskWrapper(void* param) {
    static_cast<VoicePipeline*>(param)->runVoiceLoop();
}

void VoicePipeline::queueExternalUtterance(const String& phrase) {
    xSemaphoreTake(_queueMutex, portMAX_DELAY);
    _pendingUtterance = phrase;
    _hasPending = true;
    xSemaphoreGive(_queueMutex);
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------
void VoicePipeline::runVoiceLoop() {
    const size_t N = 512;
    int16_t buf[N];
    AudioIn::getInstance().startCapture();

    while (true) {
        // 1. Commands from the iPhone Siri orb have priority
        String pending;
        bool has = false;
        xSemaphoreTake(_queueMutex, portMAX_DELAY);
        if (_hasPending) {
            pending = _pendingUtterance;
            _hasPending = false;
            has = true;
        }
        xSemaphoreGive(_queueMutex);
        if (has) {
            processEnglishUtterance(pending);
            continue;
        }

        // 2. Always-on microphone: keep I2S RX active continuously (never disable)
        size_t r = AudioIn::getInstance().readRawSamples(buf, N);
        if (r == 0) {
            AudioIn::getInstance().startCapture();
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (!detectSpeechOnset(buf, r)) continue;

        // 3. On-device speech recognition requires Wi-Fi + AI key (Whisper)
        if (!hasApiKey() || WiFi.status() != WL_CONNECTED) {
            if (!_noKeyHintShown) {
                _noKeyHintShown = true;
                DeviceState::getInstance().setVoiceFeedback(
                    "Tap the Siri orb in the app, or add an AI key to use \"Hey Marco\" hands-free.");
            }
            vTaskDelay(pdMS_TO_TICKS(1500));
            continue;
        }

        size_t maxSamples = 8000 * 5; // 5 s at 8 kHz
        size_t freeHeap = ESP.getFreeHeap();
        if (freeHeap < 70000 + maxSamples * 2) {
            maxSamples = freeHeap > 90000 ? (freeHeap - 70000) / 2 : 0;
        }
        if (maxSamples < 8000) {
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }

        int16_t* rec = (int16_t*)malloc(maxSamples * sizeof(int16_t));
        if (!rec) continue;
        size_t n = recordUtterance(rec, maxSamples, buf, r);
        String text = (n > 5000) ? transcribeWithWhisper(rec, n) : "";
        free(rec);

        if (text.length() == 0) continue;
        if (!extractWakeWordCommand(text)) {
            log_d("[Voice] Ignored speech without wake word: %s", text.c_str());
            continue;
        }

        log_i("[Voice] \"Hey Marco\" recognized. Command: \"%s\"", text.c_str());
        DeviceState::getInstance().setVisualState(VisualState::WAKE_WORD_DETECTED);

        if (text.length() < 2) {
            // "Hey Marco" alone -> chime and listen for the follow-up command
            AudioOut::getInstance().playChime(ChimeType::WAKE_UP);
            DeviceState::getInstance().setVoiceFeedback("Listening...");
            int16_t* rec2 = (int16_t*)malloc(maxSamples * sizeof(int16_t));
            if (!rec2) continue;
            size_t n2 = recordUtterance(rec2, maxSamples, nullptr, 0);
            text = (n2 > 5000) ? transcribeWithWhisper(rec2, n2) : "";
            free(rec2);
            if (text.length() == 0) {
                respond("Sorry, I didn't catch that.", false);
                continue;
            }
        }
        processEnglishUtterance(text);
    }
}

bool VoicePipeline::detectSpeechOnset(const int16_t* pcm, size_t count) {
    if (count < 32) return false;

    int64_t sum = 0;
    int16_t minVal = 32767, maxVal = -32768;
    for (size_t i = 0; i < count; i++) {
        sum += pcm[i];
        if (pcm[i] < minVal) minVal = pcm[i];
        if (pcm[i] > maxVal) maxVal = pcm[i];
    }
    float mean = (float)sum / count;
    int32_t p2p = (int32_t)maxVal - (int32_t)minVal;
    if (p2p < 2500 || p2p > 64000 || fabsf(mean) > 12000.0f) return false;

    size_t zc = 0;
    double acSq = 0.0;
    float prev = (float)pcm[0] - mean;
    for (size_t i = 1; i < count; i++) {
        float cur = (float)pcm[i] - mean;
        if ((prev >= 0.0f && cur < 0.0f) || (prev < 0.0f && cur >= 0.0f)) zc++;
        acSq += (double)cur * cur;
        prev = cur;
    }
    float rms = sqrtf((float)(acSq / count));
    float zcr = (float)zc / count;

    static uint8_t frames = 0;
    if (rms > WAKE_WORD_ENERGY_THRESHOLD && zcr > 0.05f && zcr < 0.40f) {
        if (++frames >= 3) {
            frames = 0;
            return true;
        }
    } else {
        frames = 0;
    }
    return false;
}

size_t VoicePipeline::recordUtterance(int16_t* out, size_t maxSamples, const int16_t* first, size_t firstCount) {
    size_t n = 0;
    auto push = [&](const int16_t* s, size_t c) {
        for (size_t i = 0; i + 1 < c && n < maxSamples; i += 2) {
            out[n++] = (int16_t)(((int32_t)s[i] + s[i + 1]) / 2); // 16 kHz -> 8 kHz
        }
    };
    if (first && firstCount) push(first, firstCount);

    int16_t buf[512];
    uint32_t silentMs = 0;
    bool heardSpeech = (first != nullptr);
    uint32_t start = millis();
    while (n < maxSamples && millis() - start < 6500) {
        size_t r = AudioIn::getInstance().readRawSamples(buf, 512);
        if (r == 0) {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        float rms = AudioIn::getInstance().calculateRMS(buf, r);
        push(buf, r);
        if (rms < WAKE_WORD_ENERGY_THRESHOLD * 0.6f) {
            silentMs += (r * 1000) / AUDIO_SAMPLE_RATE_IN;
            uint32_t limit = heardSpeech ? 900 : 4000;
            if (silentMs > limit) break;
        } else {
            silentMs = 0;
            heardSpeech = true;
        }
    }
    return n;
}

String VoicePipeline::transcribeWithWhisper(const int16_t* pcm, size_t samples) {
    WiFiClientSecure client;
    client.setInsecure();
    client.setTimeout(15);
    if (!client.connect("api.openai.com", 443)) {
        log_w("[Voice] Whisper connect failed");
        return "";
    }

    const String boundary = "----MarcoPodBoundary7MA4YWxk";
    String head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\nwhisper-1\r\n" +
                  "--" + boundary + "\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\nen\r\n" +
                  "--" + boundary + "\r\nContent-Disposition: form-data; name=\"prompt\"\r\n\r\nHey Marco, Hey Marko, Marco, Marko.\r\n" +
                  "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"cmd.wav\"\r\n" +
                  "Content-Type: audio/wav\r\n\r\n";
    String tail = "\r\n--" + boundary + "--\r\n";

    uint32_t dataBytes = samples * 2;
    uint8_t wav[44];
    auto w32 = [&](int o, uint32_t v) { wav[o] = v; wav[o + 1] = v >> 8; wav[o + 2] = v >> 16; wav[o + 3] = v >> 24; };
    auto w16 = [&](int o, uint16_t v) { wav[o] = v; wav[o + 1] = v >> 8; };
    memcpy(wav, "RIFF", 4); w32(4, 36 + dataBytes); memcpy(wav + 8, "WAVEfmt ", 8);
    w32(16, 16); w16(20, 1); w16(22, 1); w32(24, 8000); w32(28, 16000); w16(32, 2); w16(34, 16);
    memcpy(wav + 36, "data", 4); w32(40, dataBytes);

    size_t total = head.length() + 44 + dataBytes + tail.length();
    client.print("POST /v1/audio/transcriptions HTTP/1.0\r\nHost: api.openai.com\r\n");
    client.print("Authorization: Bearer " + _apiKey + "\r\n");
    client.print("Content-Type: multipart/form-data; boundary=" + boundary + "\r\n");
    client.print("Content-Length: " + String(total) + "\r\nConnection: close\r\n\r\n");
    client.print(head);
    client.write(wav, 44);
    const uint8_t* bytes = (const uint8_t*)pcm;
    for (size_t off = 0; off < dataBytes; off += 1024) {
        size_t chunk = (dataBytes - off > 1024) ? 1024 : dataBytes - off;
        client.write(bytes + off, chunk);
    }
    client.print(tail);

    // Skip HTTP headers
    uint32_t deadline = millis() + 15000;
    String line;
    bool ok = false;
    while (client.connected() && millis() < deadline) {
        line = client.readStringUntil('\n');
        if (line.startsWith("HTTP/")) ok = line.indexOf(" 200") > 0;
        if (line == "\r" || line.length() == 0) break;
    }
    String body;
    while ((client.connected() || client.available()) && millis() < deadline) {
        if (client.available()) body += (char)client.read();
        else vTaskDelay(pdMS_TO_TICKS(5));
    }
    client.stop();
    if (!ok) {
        log_w("[Voice] Whisper error: %s", body.substring(0, 160).c_str());
        return "";
    }

    JsonDocument doc;
    int brace = body.indexOf('{');
    if (brace < 0 || deserializeJson(doc, body.substring(brace))) return "";
    String text = doc["text"] | "";
    text.trim();
    log_i("[Voice] Whisper: \"%s\"", text.c_str());
    return text;
}

bool VoicePipeline::extractWakeWordCommand(String& text) {
    String lower = text;
    lower.toLowerCase();
    // Match "Hey Marco" / "Hey Marko" and close phonetic transcriptions of "Marko"
    const char* variants[] = {
        "hey marco", "hey marko", "hey mark o",
        "marco", "marko", "mark o", "marcos", "markov", "margo", "malko"
    };
    for (const char* v : variants) {
        int idx = lower.indexOf(v);
        if (idx >= 0 && idx < 20) { // wake word near the start ("hey marko ...")
            String cmd = text.substring(idx + strlen(v));
            while (cmd.length() && (cmd[0] == ',' || cmd[0] == '.' || cmd[0] == '!' || cmd[0] == ' ' || cmd[0] == 's')) {
                cmd.remove(0, 1);
            }
            cmd.trim();
            text = cmd;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Intent engine
// ---------------------------------------------------------------------------
void VoicePipeline::respond(const String& text, bool success) {
    log_i("[Siri] %s", text.c_str());
    auto& state = DeviceState::getInstance();
    state.setVoiceFeedback(text);
    state.setVisualState(VisualState::SIRI_SPEAKING);
    AudioOut::getInstance().speakText(text);
    state.setVisualState(success ? VisualState::COMMAND_EXECUTED : VisualState::ERROR_UNRECOGNIZED, 800);
}

void VoicePipeline::processEnglishUtterance(const String& phrase) {
    String p = phrase;
    p.trim();
    if (p.length() == 0) return;
    log_i("[Voice] Utterance: \"%s\"", p.c_str());

    auto& state = DeviceState::getInstance();
    state.setVoiceFeedback("\"" + p + "\"");
    state.setVisualState(VisualState::PROCESSING_COMMAND);

    if (parseAndExecuteIntent(p)) return;

    String answer = answerGeneralQuestion(p);
    if (answer.length() > 0) {
        respond(answer);
    } else {
        respond("Sorry, I didn't catch that. Please say your command in English.", false);
    }
}

bool VoicePipeline::parseAndExecuteIntent(const String& raw) {
    String cmd = raw;
    cmd.toLowerCase();
    cmd.replace(",", " ");
    cmd.replace(".", " ");
    cmd.replace("!", " ");
    cmd.replace("?", " ");
    cmd.replace("'", "");
    cmd.trim();
    while (cmd.indexOf("  ") >= 0) cmd.replace("  ", " ");

    if (isTurkishSpeech(cmd)) {
        respond("Sorry, I didn't catch that. Please say your command in English.", false);
        return true;
    }

    const char* prefixes[] = {"hey marco ", "hey marko ", "marco ", "marko ", "hey siri "};
    for (const char* pre : prefixes) {
        if (cmd.startsWith(pre)) {
            cmd = cmd.substring(strlen(pre));
            break;
        }
    }
    cmd.trim();

    auto& state = DeviceState::getInstance();
    bool wantsOff = hasWord(cmd, "off") || cmd.indexOf("switch off") >= 0 || cmd.indexOf("turn off") >= 0;
    bool wantsOn = hasWord(cmd, "on") && !wantsOff;

    // --- LED strip ---------------------------------------------------------
    if (cmd.indexOf("led") >= 0 || cmd.indexOf("strip") >= 0 || cmd.indexOf("brightness") >= 0 ||
        cmd.indexOf("color") >= 0 || cmd.indexOf("colour") >= 0) {
        if (cmd.indexOf("brightness") >= 0 || cmd.indexOf("dim") >= 0 || cmd.indexOf("brighter") >= 0) {
            int pct = extractNumber(cmd, -1);
            uint8_t cur = state.getLedBrightness();
            if (pct < 0) {
                int curPct = cur * 100 / 255;
                pct = (cmd.indexOf("dim") >= 0 || cmd.indexOf("lower") >= 0) ? curPct - 20 : curPct + 20;
            }
            pct = constrain(pct, 0, 100);
            state.setLedBrightness((uint8_t)(pct * 255 / 100));
            respond("LED brightness set to " + String(pct) + " percent.");
            return true;
        }

        struct NamedColor { const char* name; uint8_t r, g, b; };
        static const NamedColor colors[] = {
            {"warm white", 255, 230, 180}, {"white", 255, 255, 255}, {"blue", 0, 100, 255},
            {"red", 255, 0, 0}, {"green", 0, 255, 60}, {"purple", 147, 0, 211},
            {"cyan", 0, 242, 254}, {"yellow", 255, 215, 0}, {"orange", 255, 128, 0},
            {"pink", 255, 105, 180}};
        for (const auto& c : colors) {
            if (cmd.indexOf(c.name) >= 0) {
                state.setLedColor(c.r, c.g, c.b);
                state.setLedMode(LedAnimationMode::SOLID);
                respond(String("Okay, the LEDs are now ") + c.name + ".");
                return true;
            }
        }
        if (cmd.indexOf("rainbow") >= 0) { state.setLedMode(LedAnimationMode::RAINBOW); respond("Rainbow mode on."); return true; }
        if (cmd.indexOf("chase") >= 0) { state.setLedMode(LedAnimationMode::CHASE); respond("Chase mode on."); return true; }
        if (cmd.indexOf("breath") >= 0) { state.setLedMode(LedAnimationMode::BREATHE); respond("Breathing mode on."); return true; }
        if (cmd.indexOf("pulse") >= 0) { state.setLedMode(LedAnimationMode::PULSE); respond("Pulse mode on."); return true; }
        if (wantsOff) { state.setLedMode(LedAnimationMode::OFF); respond("LEDs turned off."); return true; }
        if (wantsOn) { state.setLedMode(LedAnimationMode::SOLID); respond("LEDs turned on."); return true; }
    }

    // --- Light relay -------------------------------------------------------
    if (cmd.indexOf("light") >= 0 || cmd.indexOf("lamp") >= 0) {
        if (wantsOff) { state.setLight(false); respond("Okay, the light is off."); return true; }
        if (wantsOn || cmd.indexOf("light up") >= 0) { state.setLight(true); respond("Okay, the light is on."); return true; }
    }

    // --- Fan relay ---------------------------------------------------------
    if (cmd.indexOf("fan") >= 0) {
        if (wantsOff || cmd.indexOf("stop") >= 0) { state.setFan(false); respond("Okay, the fan is off."); return true; }
        if (wantsOn || cmd.indexOf("start") >= 0) { state.setFan(true); respond("Okay, the fan is on."); return true; }
    }

    // --- Volume ------------------------------------------------------------
    if (cmd.indexOf("unmute") >= 0) { state.setMuted(false); respond("Sound is back on."); return true; }
    if (hasWord(cmd, "mute")) { state.setMuted(true); state.setVoiceFeedback("Muted"); return true; }
    if (cmd.indexOf("volume") >= 0 || cmd.indexOf("louder") >= 0 || cmd.indexOf("quieter") >= 0 ||
        cmd.indexOf("turn it up") >= 0 || cmd.indexOf("turn it down") >= 0) {
        uint8_t cur = state.getVolume();
        int vol = extractNumber(cmd, -1);
        if (vol < 0) {
            bool down = cmd.indexOf("down") >= 0 || cmd.indexOf("quieter") >= 0 || cmd.indexOf("lower") >= 0;
            vol = down ? (int)cur - 15 : (int)cur + 15;
        }
        vol = constrain(vol, 0, 100);
        state.setMuted(false);
        state.setVolume((uint8_t)vol);
        respond("Volume " + String(vol) + " percent.");
        return true;
    }

    // --- AirPlay music (Spotify / Apple Music on the iPhone via DACP) ------
    auto& ap = AirPlayReceiver::getInstance();
    if (cmd.indexOf("next") >= 0 || cmd.indexOf("skip") >= 0) {
        if (ap.sendDacpCommand("nextitem")) { state.setVoiceFeedback("Next track"); return true; }
        respond("Start music from Spotify or Apple Music and choose MarcoPod in AirPlay first.", false);
        return true;
    }
    if (cmd.indexOf("previous") >= 0 || cmd.indexOf("go back") >= 0) {
        if (ap.sendDacpCommand("previtem")) { state.setVoiceFeedback("Previous track"); return true; }
        respond("Start music from Spotify or Apple Music and choose MarcoPod in AirPlay first.", false);
        return true;
    }
    if (cmd.indexOf("pause") >= 0 || cmd.indexOf("stop the music") >= 0 || cmd.indexOf("stop music") >= 0 ||
        cmd == "stop") {
        if (ap.sendDacpCommand("pause")) { state.setVoiceFeedback("Paused"); return true; }
        respond("Nothing is playing on MarcoPod right now.", false);
        return true;
    }
    if (cmd.indexOf("resume") >= 0 || cmd == "play" || cmd.indexOf("play music") >= 0 ||
        cmd.indexOf("continue") >= 0) {
        if (ap.sendDacpCommand("play")) { state.setVoiceFeedback("Playing"); return true; }
        respond("Open Spotify or Apple Music on your iPhone, tap the AirPlay icon, and choose MarcoPod.", false);
        return true;
    }
    if (cmd.startsWith("play ")) {
        respond("Open Spotify or Apple Music on your iPhone, start your song, tap AirPlay and choose MarcoPod.");
        return true;
    }

    // --- Status ------------------------------------------------------------
    if (cmd.indexOf("status") >= 0) {
        String report = "The light is " + String(state.isLightOn() ? "on" : "off") +
                        ", the fan is " + String(state.isFanOn() ? "on" : "off") +
                        ", volume is " + String(state.getVolume()) + " percent, and Wi-Fi is " +
                        String(state.isWifiConnected() ? "connected." : "not connected.");
        respond(report);
        return true;
    }

    // --- Time & date -------------------------------------------------------
    if (cmd.indexOf("time") >= 0 && (cmd.indexOf("what") >= 0 || cmd.indexOf("tell") >= 0)) {
        struct tm t;
        if (!getLocalTime(&t, 200)) { respond("I can't get the time right now.", false); return true; }
        int h = t.tm_hour % 12;
        if (h == 0) h = 12;
        char b[48];
        snprintf(b, sizeof(b), "It's %d:%02d %s.", h, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
        respond(b);
        return true;
    }
    if (cmd.indexOf("date") >= 0 || cmd.indexOf("what day") >= 0 || cmd.indexOf("today") >= 0) {
        struct tm t;
        if (!getLocalTime(&t, 200)) { respond("I can't get the date right now.", false); return true; }
        char b[64];
        strftime(b, sizeof(b), "Today is %A, %B %e.", &t);
        respond(b);
        return true;
    }

    // --- Weather -----------------------------------------------------------
    if (cmd.indexOf("weather") >= 0 || cmd.indexOf("temperature") >= 0 || cmd.indexOf("rain") >= 0) {
        String w = fetchWeather();
        respond(w.length() ? w : "Sorry, I couldn't get the weather right now.", w.length() > 0);
        return true;
    }

    // --- Small talk --------------------------------------------------------
    if (cmd.indexOf("who are you") >= 0 || cmd.indexOf("your name") >= 0) {
        respond("I'm Marco, your MarcoPod assistant. I can control your lights, play music over AirPlay, and answer questions.");
        return true;
    }
    if (cmd.indexOf("thank") >= 0) { respond("You're welcome!"); return true; }
    if (cmd == "hello" || cmd == "hi" || cmd.startsWith("hello ") || cmd.startsWith("hi ") ||
        cmd.indexOf("good morning") >= 0 || cmd.indexOf("good evening") >= 0) {
        respond("Hi there! What can I do for you?");
        return true;
    }
    if (cmd.indexOf("how are you") >= 0) { respond("I'm doing great, thanks for asking!"); return true; }
    if (cmd.indexOf("joke") >= 0) {
        static const char* jokes[] = {
            "Why don't scientists trust atoms? Because they make up everything.",
            "I told my Wi-Fi a joke, but it didn't get the connection.",
            "Why did the speaker break up with the microphone? It felt too much feedback.",
            "Parallel lines have so much in common. It's a shame they'll never meet."};
        respond(jokes[esp_random() % 4]);
        return true;
    }

    return false;
}

String VoicePipeline::answerGeneralQuestion(const String& question) {
    if (WiFi.status() != WL_CONNECTED) return "";
    if (hasApiKey()) {
        String a = askLlm(question);
        if (a.length()) return a;
    }
    return lookupWikipedia(question);
}

String VoicePipeline::askLlm(const String& question) {
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.useHTTP10(true);
    http.setTimeout(12000);
    if (!http.begin(client, "https://api.openai.com/v1/chat/completions")) return "";
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", "Bearer " + _apiKey);

    JsonDocument req;
    req["model"] = "gpt-4o-mini";
    req["max_tokens"] = 90;
    req["temperature"] = 0.6;
    JsonArray msgs = req["messages"].to<JsonArray>();
    JsonObject sys = msgs.add<JsonObject>();
    sys["role"] = "system";
    sys["content"] = "You are Marco, a friendly voice assistant like Siri living inside a HomePod-style "
                     "smart speaker called MarcoPod. Always reply in English only, in one or two short "
                     "spoken sentences. No markdown, no lists, no emojis.";
    JsonObject usr = msgs.add<JsonObject>();
    usr["role"] = "user";
    usr["content"] = question;

    String body;
    serializeJson(req, body);
    int code = http.POST(body);
    String out;
    if (code == 200) {
        JsonDocument filter;
        filter["choices"][0]["message"]["content"] = true;
        JsonDocument resp;
        if (!deserializeJson(resp, http.getStream(), DeserializationOption::Filter(filter))) {
            out = resp["choices"][0]["message"]["content"].as<String>();
        }
    } else {
        log_w("[Siri] LLM HTTP %d", code);
    }
    http.end();
    out.trim();
    return out;
}

String VoicePipeline::lookupWikipedia(const String& question) {
    String q = question;
    q.toLowerCase();
    q.replace("?", "");
    q.trim();
    const char* starts[] = {"who is ", "who was ", "what is ", "what are ", "what was ", "tell me about ", "whats "};
    String topic;
    for (const char* s : starts) {
        int idx = q.indexOf(s);
        if (idx >= 0) {
            topic = q.substring(idx + strlen(s));
            break;
        }
    }
    if (topic.length() == 0) return "";
    if (topic.startsWith("a ")) topic = topic.substring(2);
    if (topic.startsWith("an ")) topic = topic.substring(3);
    if (topic.startsWith("the ")) topic = topic.substring(4);
    topic.trim();
    if (topic.length() == 0) return "";
    topic.replace(" ", "_");

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(8000);
    http.setUserAgent("MarcoPod/1.0");
    if (!http.begin(client, "https://en.wikipedia.org/api/rest_v1/page/summary/" + urlEncode(topic))) return "";
    String out;
    if (http.GET() == 200) {
        JsonDocument filter;
        filter["extract"] = true;
        JsonDocument doc;
        if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
            String ext = doc["extract"] | "";
            int dot = ext.indexOf(". ");
            out = (dot > 0) ? ext.substring(0, dot + 1) : ext;
            if (out.length() > 220) out = out.substring(0, 217) + "...";
        }
    }
    http.end();
    return out;
}

String VoicePipeline::fetchWeather() {
    HTTPClient http;
    WiFiClient client;
    http.setTimeout(6000);
    http.setUserAgent("curl/8.0");
    if (!http.begin(client, "http://wttr.in/?format=%C+%t&m")) return "";
    String out;
    if (http.GET() == 200) {
        String w = http.getString();
        w.trim();
        w.replace("+", "");
        w.replace("°C", "");
        int sp = w.lastIndexOf(' ');
        if (sp > 0) {
            String cond = w.substring(0, sp);
            String temp = w.substring(sp + 1);
            cond.toLowerCase();
            cond.trim();
            out = "It's currently " + cond + " and " + temp + " degrees Celsius.";
        }
    }
    http.end();
    return out;
}

bool VoicePipeline::isTurkishSpeech(const String& text) {
    // Turkish-only letters (UTF-8): ı ş ğ İ Ş Ğ
    const char* letters[] = {"\xC4\xB1", "\xC5\x9F", "\xC4\x9F", "\xC4\xB0", "\xC5\x9E", "\xC4\x9E"};
    for (const char* l : letters) {
        if (text.indexOf(l) >= 0) return true;
    }
    const char* words[] = {"isik", "isigi", "kapat", "lamba", "merhaba", "evet", "hayir",
                           "lutfen", "tesekkurler", "nasilsin", "sesi", "fani", "ac"};
    for (const char* w : words) {
        if (hasWord(text, w)) return true;
    }
    return false;
}

void VoicePipeline::runHardwareSelfTest() {
    log_i("=== Hardware Self-Test ===");
    auto& s = DeviceState::getInstance();
    s.setVisualState(VisualState::WAKE_WORD_DETECTED);
    vTaskDelay(pdMS_TO_TICKS(800));
    s.setVisualState(VisualState::SIRI_SPEAKING);
    vTaskDelay(pdMS_TO_TICKS(800));
    AudioOut::getInstance().playChime(ChimeType::CONFIRMATION);
    s.setLight(true);
    vTaskDelay(pdMS_TO_TICKS(800));
    s.setLight(false);
    s.setFan(true);
    vTaskDelay(pdMS_TO_TICKS(800));
    s.setFan(false);
    s.setVisualState(VisualState::COMMAND_EXECUTED, 800);
    log_i("=== Self-Test Done ===");
}
