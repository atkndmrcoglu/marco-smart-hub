#pragma once

#include <Arduino.h>
#include <atomic>
#include <array>
#include <string>
#include <netinet/in.h>
#include <sys/socket.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include "alac.h"

// Native Apple AirPlay (RAOP _raop._tcp) Receiver for ESP32-C6
// Streams Spotify, Apple Music, YouTube, and system audio directly from iPhone/Mac over Wi-Fi!
class AirPlayReceiver {
public:
    static AirPlayReceiver& getInstance();

    bool start(const char* speakerName = "MarcoPod");
    void registerMdnsService();
    bool isStreaming() const { return _streaming.load(); }

    // DACP Remote Control back to iPhone (Spotify / Apple Music)
    bool sendDacpCommand(const char* command); // "play", "pause", "nextitem", "previtem"

private:
    AirPlayReceiver();

    static constexpr uint32_t SAMPLE_RATE = 44100;
    static constexpr size_t FRAME_SAMPLES = 352;
    static constexpr size_t FRAME_BYTES = FRAME_SAMPLES * 4;
    static constexpr size_t BUFFER_FRAMES = 32; // ~256ms jitter buffer (~45 KB SRAM)

    struct Frame {
        uint8_t pcm[FRAME_BYTES];
        uint32_t timestamp;
        uint16_t sequence;
        uint16_t length;
        bool ready;
    };

    static void rtspTaskWrapper(void* arg);
    static void rtpTaskWrapper(void* arg);
    static void playbackTaskWrapper(void* arg);

    void serveRtsp();
    bool handleRtspRequest(int sock, std::string& readAhead);
    bool setupAudioSession(const std::string& transport);
    void cleanupAudioSession();
    void resetAudioBuffer(const std::string& rtpInfo);
    void receiveRtpLoop();
    bool receiveRtpPacket(size_t socketIdx);
    void requestResend(uint16_t firstSeq, uint16_t count);
    bool playNextFrame();

    String _speakerName;
    bool _mdnsRegistered;
    std::atomic<bool> _running{false};
    std::atomic<bool> _abort{false};
    std::atomic<bool> _audioRunning{false};
    std::atomic<bool> _streaming{false};

    int _listenSock{-1};
    sockaddr_in _peerAddr{};
    sockaddr_in _localAddr{};
    std::array<int, 3> _udpSockets{-1, -1, -1};
    std::array<uint16_t, 3> _localPorts{};
    uint16_t _peerControlPort{0};
    uint16_t _peerTimingPort{0};
    std::array<uint8_t, 6> _mac{};

    bool _isAlac{true};
    bool _encrypted{false};
    std::array<uint8_t, 24> _alacCookie{};
    std::array<uint8_t, 16> _aesKey{};
    std::array<uint8_t, 16> _aesIv{};
    alac_file* _alacDecoder{nullptr};

    Frame* _frames{nullptr};
    SemaphoreHandle_t _audioMutex{nullptr};
    SemaphoreHandle_t _rtpDone{nullptr};
    SemaphoreHandle_t _playDone{nullptr};
    TaskHandle_t _rtpTask{nullptr};
    TaskHandle_t _playTask{nullptr};

    bool _recording{false};
    bool _haveSequence{false};
    uint16_t _readSeq{0};
    uint16_t _latestSeq{0};
    uint32_t _resendReqMs{0};

    std::string _dacpId;
    std::string _activeRemote;
};
