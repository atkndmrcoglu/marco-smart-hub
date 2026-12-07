#include "airplay_receiver.h"
#include "audio_out.h"
#include "device_state.h"
#include <esp_mac.h>
#include <mdns.h>
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/md.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <sys/poll.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <map>
#include <vector>
#include <algorithm>

// Public RAOP protocol RSA key (AirPort Express / AirPlay 1 interoperability)
static constexpr char kRaopPrivateKey[] =
    "-----BEGIN RSA PRIVATE KEY-----\n"
    "MIIEpQIBAAKCAQEA59dE8qLieItsH1WgjrcFRKj6eUWqi+bGLOX1HL3U3GhC/j0Qg90u3sG/1CUt\n"
    "wC5vOYvfDmFI6oSFXi5ELabWJmT2dKHzBJKa3k9ok+8t9ucRqMd6DZHJ2YCCLlDRKSKv6kDqnw4U\n"
    "wPdpOMXziC/AMj3Z/lUVX1G7WSHCAWKf1zNS1eLvqr+boEjXuBOitnZ/bDzPHrTOZz0Dew0uowxf\n"
    "/+sG+NCK3eQJVxqcaJ/vEHKIVd2M+5qL71yJQ+87X6oV3eaYvt3zWZYD6z5vYTcrtij2VZ9Zmni/\n"
    "UAaHqn9JdsBWLUEpVviYnhimNVvYFZeCXg/IdTQ+x4IRdiXNv5hEewIDAQABAoIBAQDl8Axy9XfW\n"
    "BLmkzkEiqoSwF0PsmVrPzH9KsnwLGH+QZlvjWd8SWYGN7u1507HvhF5N3drJoVU3O14nDY4TFQAa\n"
    "LlJ9VM35AApXaLyY1ERrN7u9ALKd2LUwYhM7Km539O4yUFYikE2nIPscEsA5ltpxOgUGCY7b7ez5\n"
    "NtD6nL1ZKauw7aNXmVAvmJTcuPxWmoktF3gDJKK2wxZuNGcJE0uFQEG4Z3BrWP7yoNuSK3dii2jm\n"
    "lpPHr0O/KnPQtzI3eguhe0TwUem/eYSdyzMyVx/YpwkzwtYL3sR5k0o9rKQLtvLzfAqdBxBurciz\n"
    "aaA/L0HIgAmOit1GJA2saMxTVPNhAoGBAPfgv1oeZxgxmotiCcMXFEQEWflzhWYTsXrhUIuz5jFu\n"
    "a39GLS99ZEErhLdrwj8rDDViRVJ5skOp9zFvlYAHs0xh92ji1E7V/ysnKBfsMrPkk5KSKPrnjndM\n"
    "oPdevWnVkgJ5jxFuNgxkOLMuG9i53B4yMvDTCRiIPMQ++N2iLDaRAoGBAO9v//mU8eVkQaoANf0Z\n"
    "oMjW8CN4xwWA2cSEIHkd9AfFkftuv8oyLDCG3ZAf0vrhrrtkrfa7ef+AUb69DNggq4mHQAYBp7L+\n"
    "k5DKzJrKuO0r+R0YbY9pZD1+/g9dVt91d6LQNepUE/yY2PP5CNoFmjedpLHMOPFdVgqDzDFxU8hL\n"
    "AoGBANDrr7xAJbqBjHVwIzQ4To9pb4BNeqDndk5Qe7fT3+/H1njGaC0/rXE0Qb7q5ySgnsCb3DvA\n"
    "cJyRM9SJ7OKlGt0FMSdJD5KG0XPIpAVNwgpXXH5MDJg09KHeh0kXo+QA6viFBi21y340NonnEfdf\n"
    "54PX4ZGS/Xac1UK+pLkBB+zRAoGAf0AY3H3qKS2lMEI4bzEFoHeK3G895pDaK3TFBVmD7fV0Zhov\n"
    "17fegFPMwOII8MisYm9ZfT2Z0s5Ro3s5rkt+nvLAdfC/PYPKzTLalpGSwomSNYJcB9HNMlmhkGzc\n"
    "1JnLYT4iyUyx6pcZBmCd8bD0iwY/FzcgNDaUmbX9+XDvRA0CgYEAkE7pIPlE71qvfJQgoA9em0gI\n"
    "LAuE4Pu13aKiJnfft7hIjbK+5kyb3TysZvoyDnb3HOKvInK7vXbKuU4ISgxB2bB3HcYzQMGsz1qJ\n"
    "2gG0N5hvJpzwwhbhXqFKA4zaaSrw622wDniAK5MlIE0tIAKKP4yxNGjoD2QYjhBGuhvkWKY=\n"
    "-----END RSA PRIVATE KEY-----";

static inline uint16_t readBe16(const uint8_t* p) {
    return (uint16_t(p[0]) << 8) | p[1];
}
static inline uint32_t readBe32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
static inline void writeBe32(uint8_t* p, uint32_t v) {
    p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v;
}
static inline int16_t seqDelta(uint16_t a, uint16_t b) {
    return int16_t(uint16_t(a - b));
}

static bool sendAll(int sock, const std::string& data) {
    size_t offset = 0;
    uint32_t deadline = millis() + 2000;
    while (offset < data.size()) {
        if ((int32_t)(deadline - millis()) <= 0) return false;
        pollfd fd{sock, POLLOUT, 0};
        if (poll(&fd, 1, 100) <= 0) continue;
        int n = send(sock, data.data() + offset, data.size() - offset, MSG_DONTWAIT);
        if (n <= 0) return false;
        offset += n;
    }
    return true;
}

static bool decodeBase64(std::string input, std::vector<uint8_t>& output) {
    while (!input.empty() && (input.back() == '\r' || input.back() == '\n' || input.back() == ' ')) {
        input.pop_back();
    }
    while (input.size() % 4) input.push_back('=');
    output.resize(input.size() / 4 * 3 + 4);
    size_t size = 0;
    if (mbedtls_base64_decode(output.data(), output.size(), &size,
                              reinterpret_cast<const uint8_t*>(input.data()), input.size()) != 0) {
        return false;
    }
    output.resize(size);
    return true;
}

static std::string encodeBase64(const uint8_t* data, size_t size) {
    std::string output((size + 2) / 3 * 4 + 4, '\0');
    size_t written = 0;
    if (mbedtls_base64_encode(reinterpret_cast<uint8_t*>(output.data()), output.size(), &written, data, size) != 0) {
        return {};
    }
    output.resize(written);
    while (!output.empty() && output.back() == '=') output.pop_back();
    return output;
}

static bool raopRsaOperation(const std::vector<uint8_t>& input, bool isChallenge, std::vector<uint8_t>& output) {
    mbedtls_pk_context key;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context rng;
    mbedtls_pk_init(&key);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&rng);

    const uint8_t pers[] = "marcopod-raop";
    int res = mbedtls_ctr_drbg_seed(&rng, mbedtls_entropy_func, &entropy, pers, sizeof(pers) - 1);
    if (res == 0) {
        res = mbedtls_pk_parse_key(&key, reinterpret_cast<const uint8_t*>(kRaopPrivateKey),
                                   sizeof(kRaopPrivateKey), nullptr, 0, mbedtls_ctr_drbg_random, &rng);
    }
    if (res == 0) {
        mbedtls_rsa_context* rsa = mbedtls_pk_rsa(key);
        size_t modLen = mbedtls_rsa_get_len(rsa);
        output.resize(modLen);
        if (isChallenge && input.size() <= modLen - 11) {
            std::vector<uint8_t> padded(modLen, 0xFF);
            padded[0] = 0x00;
            padded[1] = 0x01;
            padded[modLen - input.size() - 1] = 0x00;
            std::copy(input.begin(), input.end(), padded.end() - input.size());
            res = mbedtls_rsa_private(rsa, mbedtls_ctr_drbg_random, &rng, padded.data(), output.data());
        } else if (!isChallenge && input.size() == modLen) {
            size_t written = 0;
            mbedtls_rsa_set_padding(rsa, MBEDTLS_RSA_PKCS_V21, MBEDTLS_MD_SHA1);
            res = mbedtls_rsa_rsaes_oaep_decrypt(rsa, mbedtls_ctr_drbg_random, &rng,
                                                 nullptr, 0, &written,
                                                 input.data(), output.data(), output.size());
            if (res == 0) output.resize(written);
        } else {
            res = -1;
        }
    }

    mbedtls_pk_free(&key);
    mbedtls_ctr_drbg_free(&rng);
    mbedtls_entropy_free(&entropy);
    return res == 0;
}

static std::string sdpAttr(const std::string& body, const char* key) {
    std::string prefix = std::string("a=") + key + ":";
    size_t pos = body.find(prefix);
    if (pos == std::string::npos) return {};
    pos += prefix.size();
    size_t end = body.find_first_of("\r\n", pos);
    return body.substr(pos, end == std::string::npos ? std::string::npos : (end - pos));
}

static bool parseAlacFmtp(const std::string& text, std::array<uint8_t, 24>& cookie) {
    uint32_t v[12] = {};
    int count = sscanf(text.c_str(), "%u %u %u %u %u %u %u %u %u %u %u %u",
                       &v[0], &v[1], &v[2], &v[3], &v[4], &v[5],
                       &v[6], &v[7], &v[8], &v[9], &v[10], &v[11]);
    if (count < 12) return false;
    writeBe32(cookie.data(), v[1]);
    for (size_t i = 0; i < 6; ++i) cookie[4 + i] = (uint8_t)v[2 + i];
    cookie[10] = (uint8_t)(v[8] >> 8);
    cookie[11] = (uint8_t)(v[8] & 0xFF);
    writeBe32(cookie.data() + 12, v[9]);
    writeBe32(cookie.data() + 16, v[10]);
    writeBe32(cookie.data() + 20, v[11]);
    return true;
}

static bool parseParamU16(const std::string& text, const char* key, uint16_t& out) {
    std::string prefix = std::string(key) + "=";
    size_t pos = text.find(prefix);
    if (pos == std::string::npos) return false;
    unsigned val = 0;
    if (sscanf(text.c_str() + pos + prefix.size(), "%u", &val) == 1) {
        out = (uint16_t)val;
        return true;
    }
    return false;
}

static void parseDmapMetadata(const uint8_t* data, size_t len, String& title, String& artist, int depth = 0) {
    if (depth > 4) return;
    size_t offset = 0;
    while (offset + 8 <= len) {
        char tag[5] = {(char)data[offset], (char)data[offset + 1], (char)data[offset + 2], (char)data[offset + 3], 0};
        uint32_t sz = readBe32(data + offset + 4);
        offset += 8;
        if (offset + sz > len) break;
        if (strcmp(tag, "mlit") == 0 || strcmp(tag, "mlcl") == 0 || strcmp(tag, "mdcl") == 0 || strcmp(tag, "cmst") == 0) {
            parseDmapMetadata(data + offset, sz, title, artist, depth + 1);
        } else if ((strcmp(tag, "minm") == 0 || strcmp(tag, "cann") == 0) && sz > 0 && sz < 256) {
            title = String((const char*)(data + offset)).substring(0, sz);
        } else if ((strcmp(tag, "asar") == 0 || strcmp(tag, "cana") == 0) && sz > 0 && sz < 256) {
            artist = String((const char*)(data + offset)).substring(0, sz);
        }
        offset += sz;
    }
}

AirPlayReceiver& AirPlayReceiver::getInstance() {
    static AirPlayReceiver instance;
    return instance;
}

AirPlayReceiver::AirPlayReceiver()
    : _speakerName("MarcoPod"), _mdnsRegistered(false) {}

void AirPlayReceiver::registerMdnsService() {
    esp_efuse_mac_get_default(_mac.data());
    char instance[64];
    snprintf(instance, sizeof(instance), "%02X%02X%02X%02X%02X%02X@%s",
             _mac[0], _mac[1], _mac[2], _mac[3], _mac[4], _mac[5], _speakerName.c_str());

    mdns_service_remove("_raop", "_tcp");

    mdns_txt_item_t txt[] = {
        {"txtvers", "1"},
        {"ch", "2"},
        {"cn", "0,1"},
        {"et", "0,1"},
        {"ek", "1"},
        {"sv", "false"},
        {"da", "true"},
        {"sr", "44100"},
        {"ss", "16"},
        {"vn", "3"},
        {"tp", "UDP"},
        {"md", "0,2"},
        {"pw", "false"},
        {"sm", "false"},
        {"am", "AirPort4,107"},
        {"vs", "105.1"}
    };

    esp_err_t err = mdns_service_add(instance, "_raop", "_tcp", 5000, txt, sizeof(txt) / sizeof(txt[0]));
    if (err == ESP_OK) {
        _mdnsRegistered = true;
        log_i("AirPlay Receiver advertised on mDNS as \"%s\" (_raop._tcp:5000)", instance);
    } else {
        log_w("AirPlay mDNS service add returned %d (will retry when Wi-Fi mDNS starts)", err);
    }
}

bool AirPlayReceiver::start(const char* speakerName) {
    if (_running.load()) {
        registerMdnsService();
        return true;
    }
    _speakerName = speakerName;

    _listenSock = socket(AF_INET, SOCK_STREAM, 0);
    if (_listenSock < 0) {
        log_e("AirPlay: Failed to create RTSP socket");
        return false;
    }

    int opt = 1;
    setsockopt(_listenSock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(5000);

    if (bind(_listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(_listenSock, 2) != 0) {
        log_e("AirPlay: Failed to bind/listen on port 5000 (errno=%d)", errno);
        close(_listenSock);
        _listenSock = -1;
        return false;
    }

    registerMdnsService();
    _running.store(true);

    if (xTaskCreate(rtspTaskWrapper, "AirPlayRtsp", 10240, this, 3, nullptr) != pdPASS) {
        _running.store(false);
        close(_listenSock);
        _listenSock = -1;
        return false;
    }

    log_i("AirPlay RTSP server listening on TCP port 5000");
    return true;
}

void AirPlayReceiver::rtspTaskWrapper(void* arg) {
    static_cast<AirPlayReceiver*>(arg)->serveRtsp();
    vTaskDelete(nullptr);
}

void AirPlayReceiver::serveRtsp() {
    while (_running.load()) {
        pollfd pfd{_listenSock, POLLIN, 0};
        if (poll(&pfd, 1, 200) <= 0) continue;

        socklen_t len = sizeof(_peerAddr);
        int clientSock = accept(_listenSock, reinterpret_cast<sockaddr*>(&_peerAddr), &len);
        if (clientSock < 0) continue;

        int keepAlive = 1, keepIdle = 25, keepIntvl = 10, keepCnt = 3;
        setsockopt(clientSock, SOL_SOCKET, SO_KEEPALIVE, &keepAlive, sizeof(keepAlive));
        setsockopt(clientSock, IPPROTO_TCP, TCP_KEEPIDLE, &keepIdle, sizeof(keepIdle));
        setsockopt(clientSock, IPPROTO_TCP, TCP_KEEPINTVL, &keepIntvl, sizeof(keepIntvl));
        setsockopt(clientSock, IPPROTO_TCP, TCP_KEEPCNT, &keepCnt, sizeof(keepCnt));

        socklen_t localLen = sizeof(_localAddr);
        getsockname(clientSock, reinterpret_cast<sockaddr*>(&_localAddr), &localLen);

        char ipBuf[32] = {};
        inet_ntop(AF_INET, &_peerAddr.sin_addr, ipBuf, sizeof(ipBuf));
        log_i("[AirPlay] iPhone/Mac connected from %s", ipBuf);

        _abort.store(false);
        _encrypted = false;
        _isAlac = true;
        std::string readAhead;

        while (_running.load() && !_abort.load()) {
            if (readAhead.empty()) {
                pollfd spfd{clientSock, POLLIN, 0};
                int pr = poll(&spfd, 1, 150);
                if (pr < 0) break;
                if (pr == 0) continue;
            }
            if (!handleRtspRequest(clientSock, readAhead)) {
                break;
            }
        }

        cleanupAudioSession();
        close(clientSock);
        log_i("[AirPlay] Session closed");
    }
}

static bool readLineFromSock(int sock, std::string& buf, std::string& outLine, uint32_t timeoutMs = 4000) {
    outLine.clear();
    uint32_t deadline = millis() + timeoutMs;
    while ((int32_t)(deadline - millis()) > 0) {
        size_t nl = buf.find('\n');
        if (nl != std::string::npos) {
            outLine = buf.substr(0, nl);
            if (!outLine.empty() && outLine.back() == '\r') outLine.pop_back();
            buf.erase(0, nl + 1);
            return true;
        }
        pollfd fd{sock, POLLIN, 0};
        if (poll(&fd, 1, 80) <= 0) continue;
        char tmp[512];
        int n = recv(sock, tmp, sizeof(tmp), MSG_DONTWAIT);
        if (n <= 0) return false;
        buf.append(tmp, n);
    }
    return false;
}

static bool readExactFromSock(int sock, std::string& buf, std::string& outBody, size_t count, uint32_t timeoutMs = 4000) {
    outBody.clear();
    uint32_t deadline = millis() + timeoutMs;
    while (buf.size() < count && (int32_t)(deadline - millis()) > 0) {
        pollfd fd{sock, POLLIN, 0};
        if (poll(&fd, 1, 80) <= 0) continue;
        char tmp[512];
        int n = recv(sock, tmp, sizeof(tmp), MSG_DONTWAIT);
        if (n <= 0) return false;
        buf.append(tmp, n);
    }
    if (buf.size() < count) return false;
    outBody = buf.substr(0, count);
    buf.erase(0, count);
    return true;
}

bool AirPlayReceiver::handleRtspRequest(int sock, std::string& readAhead) {
    std::string reqLine;
    if (!readLineFromSock(sock, readAhead, reqLine)) return false;

    size_t sp = reqLine.find(' ');
    if (sp == std::string::npos) return false;
    std::string method = reqLine.substr(0, sp);

    std::map<std::string, std::string> headers;
    std::string line;
    while (true) {
        if (!readLineFromSock(sock, readAhead, line)) return false;
        if (line.empty()) break;
        size_t col = line.find(':');
        if (col == std::string::npos) continue;
        std::string k = line.substr(0, col);
        std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return std::tolower(c); });
        size_t valStart = line.find_first_not_of(" \t", col + 1);
        headers[k] = (valStart == std::string::npos) ? "" : line.substr(valStart);
    }

    if (!headers.count("cseq")) return false;
    if (headers.count("dacp-id")) _dacpId = headers["dacp-id"];
    if (headers.count("active-remote")) _activeRemote = headers["active-remote"];

    std::string body;
    if (headers.count("content-length")) {
        size_t cl = strtoul(headers["content-length"].c_str(), nullptr, 10);
        if (cl > 16384) return false;
        if (cl > 0 && !readExactFromSock(sock, readAhead, body, cl)) return false;
    }

    int status = 200;
    std::string extra;

    // Handle Apple-Challenge RSA authentication
    if (headers.count("apple-challenge")) {
        std::vector<uint8_t> challenge, sig;
        if (decodeBase64(headers["apple-challenge"], challenge)) {
            const uint8_t* ipBytes = reinterpret_cast<const uint8_t*>(&_localAddr.sin_addr);
            challenge.insert(challenge.end(), ipBytes, ipBytes + 4);
            challenge.insert(challenge.end(), _mac.begin(), _mac.end());
            if (challenge.size() < 32) challenge.resize(32, 0);
            if (raopRsaOperation(challenge, true, sig)) {
                extra += "Apple-Response: " + encodeBase64(sig.data(), sig.size()) + "\r\n";
            }
        }
    }

    if (method == "OPTIONS") {
        extra += "Public: ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER\r\n";
    } else if (method == "ANNOUNCE") {
        cleanupAudioSession();
        std::string rtpmap = sdpAttr(body, "rtpmap");
        if (rtpmap.find("L16") != std::string::npos) {
            _isAlac = false;
        } else {
            _isAlac = true;
            parseAlacFmtp(sdpAttr(body, "fmtp"), _alacCookie);
        }

        std::string rsaAesKey = sdpAttr(body, "rsaaeskey");
        std::string aesIv = sdpAttr(body, "aesiv");
        _encrypted = !rsaAesKey.empty() && !aesIv.empty();
        if (_encrypted) {
            std::vector<uint8_t> wrapped, unwrapped, iv;
            if (decodeBase64(rsaAesKey, wrapped) &&
                raopRsaOperation(wrapped, false, unwrapped) &&
                unwrapped.size() >= 16 &&
                decodeBase64(aesIv, iv) &&
                iv.size() >= 16) {
                std::copy(unwrapped.begin(), unwrapped.begin() + 16, _aesKey.begin());
                std::copy(iv.begin(), iv.begin() + 16, _aesIv.begin());
            } else {
                log_e("[AirPlay] Failed to unwrap AES key");
                status = 415;
            }
        }
        log_i("[AirPlay] ANNOUNCE codec=%s encrypted=%d", _isAlac ? "ALAC" : "PCM", _encrypted);
    } else if (method == "SETUP") {
        if (!setupAudioSession(headers["transport"])) {
            status = 503;
        } else {
            extra += "Transport: RTP/AVP/UDP;unicast;mode=record;server_port=" + std::to_string(_localPorts[0]) +
                     ";control_port=" + std::to_string(_localPorts[1]) +
                     ";timing_port=" + std::to_string(_localPorts[2]) + "\r\n";
            extra += "Session: 1\r\n";
        }
    } else if (method == "RECORD") {
        resetAudioBuffer(headers["rtp-info"]);
        if (_audioMutex) {
            xSemaphoreTake(_audioMutex, portMAX_DELAY);
            _recording = true;
            xSemaphoreGive(_audioMutex);
        }
        _streaming.store(true);
        DeviceState::getInstance().setMusicState(true, "AirPlay Streaming");
        DeviceState::getInstance().setVoiceFeedback("AirPlay Connected");
        extra += "Audio-Latency: 11025\r\n";
    } else if (method == "FLUSH") {
        resetAudioBuffer(headers["rtp-info"]);
    } else if (method == "PAUSE") {
        if (_audioMutex) {
            xSemaphoreTake(_audioMutex, portMAX_DELAY);
            _recording = false;
            xSemaphoreGive(_audioMutex);
        }
        _streaming.store(false);
        DeviceState::getInstance().setMusicState(false, "Paused");
    } else if (method == "TEARDOWN") {
        cleanupAudioSession();
        _abort.store(true);
        extra += "Connection: close\r\n";
    } else if (method == "SET_PARAMETER") {
        std::string ct = headers["content-type"];
        if (ct.find("application/x-dmap-tagged") != std::string::npos && !body.empty()) {
            String title = "", artist = "";
            parseDmapMetadata(reinterpret_cast<const uint8_t*>(body.data()), body.size(), title, artist);
            if (title.length() > 0) {
                String label = artist.length() > 0 ? (title + " — " + artist) : title;
                DeviceState::getInstance().setMusicState(true, label);
                DeviceState::getInstance().setVoiceFeedback("AirPlay: " + label);
                log_i("[AirPlay] Track: %s", label.c_str());
            }
        } else if (body.rfind("volume:", 0) == 0) {
            float db = strtof(body.c_str() + 7, nullptr);
            if (db <= -140.0f) {
                DeviceState::getInstance().setMuted(true);
            } else {
                DeviceState::getInstance().setMuted(false);
                float norm = std::clamp(1.0f + db / 30.0f, 0.0f, 1.0f);
                uint8_t volPct = (uint8_t)(norm * 100.0f);
                DeviceState::getInstance().setVolume(volPct);
            }
        }
    }

    std::string resp = "RTSP/1.0 " + std::to_string(status) + (status == 200 ? " OK\r\n" : " Error\r\n") +
                       "CSeq: " + headers["cseq"] + "\r\n" +
                       "Audio-Jack-Status: connected; type=analog\r\n" + extra + "\r\n";
    return sendAll(sock, resp);
}

bool AirPlayReceiver::setupAudioSession(const std::string& transport) {
    parseParamU16(transport, "control_port", _peerControlPort);
    parseParamU16(transport, "timing_port", _peerTimingPort);

    _frames = static_cast<Frame*>(calloc(BUFFER_FRAMES, sizeof(Frame)));
    _audioMutex = xSemaphoreCreateMutex();
    _rtpDone = xSemaphoreCreateBinary();
    _playDone = xSemaphoreCreateBinary();
    if (!_frames || !_audioMutex || !_rtpDone || !_playDone) {
        cleanupAudioSession();
        return false;
    }

    if (_isAlac) {
        _alacDecoder = alac_create(16, 2);
        if (!_alacDecoder) {
            cleanupAudioSession();
            return false;
        }
        alignas(4) char fullCookie[48] = {};
        memcpy(fullCookie + 24, _alacCookie.data(), 24);
        alac_set_info(_alacDecoder, fullCookie);
    }

    for (size_t i = 0; i < 3; ++i) {
        _udpSockets[i] = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_addr.s_addr = htonl(INADDR_ANY);
        bindAddr.sin_port = 0;
        socklen_t sl = sizeof(bindAddr);
        if (_udpSockets[i] < 0 ||
            bind(_udpSockets[i], reinterpret_cast<sockaddr*>(&bindAddr), sl) != 0 ||
            getsockname(_udpSockets[i], reinterpret_cast<sockaddr*>(&bindAddr), &sl) != 0) {
            cleanupAudioSession();
            return false;
        }
        _localPorts[i] = ntohs(bindAddr.sin_port);
    }

    if (!AudioOut::getInstance().beginStream(SAMPLE_RATE)) {
        cleanupAudioSession();
        return false;
    }

    _recording = false;
    _haveSequence = false;
    _audioRunning.store(true);

    if (xTaskCreate(rtpTaskWrapper, "AirPlayRtp", 6144, this, 5, &_rtpTask) != pdPASS ||
        xTaskCreate(playbackTaskWrapper, "AirPlayOut", 4096, this, 5, &_playTask) != pdPASS) {
        cleanupAudioSession();
        return false;
    }

    log_i("[AirPlay] Audio ports ready: server=%u ctrl=%u timing=%u",
          _localPorts[0], _localPorts[1], _localPorts[2]);
    return true;
}

void AirPlayReceiver::cleanupAudioSession() {
    _audioRunning.store(false);
    _streaming.store(false);

    if (_rtpTask) {
        xSemaphoreTake(_rtpDone, pdMS_TO_TICKS(1000));
        vTaskDelete(_rtpTask);
        _rtpTask = nullptr;
    }
    if (_playTask) {
        xSemaphoreTake(_playDone, pdMS_TO_TICKS(1000));
        vTaskDelete(_playTask);
        _playTask = nullptr;
    }

    for (auto& s : _udpSockets) {
        if (s >= 0) close(s);
        s = -1;
    }

    if (_alacDecoder) {
        alac_free(_alacDecoder);
        _alacDecoder = nullptr;
    }
    if (_frames) {
        free(_frames);
        _frames = nullptr;
    }
    if (_rtpDone) { vSemaphoreDelete(_rtpDone); _rtpDone = nullptr; }
    if (_playDone) { vSemaphoreDelete(_playDone); _playDone = nullptr; }
    if (_audioMutex) { vSemaphoreDelete(_audioMutex); _audioMutex = nullptr; }

    AudioOut::getInstance().endStream();
    DeviceState::getInstance().setMusicState(false, "");
    DeviceState::getInstance().setVoiceFeedback("Ready");
}

void AirPlayReceiver::resetAudioBuffer(const std::string& rtpInfo) {
    if (!_audioMutex || !_frames) return;
    xSemaphoreTake(_audioMutex, portMAX_DELAY);
    for (size_t i = 0; i < BUFFER_FRAMES; ++i) _frames[i].ready = false;
    uint16_t seq = 0;
    if (parseParamU16(rtpInfo, "seq", seq)) {
        _readSeq = seq;
        _latestSeq = uint16_t(seq - 1);
        _haveSequence = true;
    } else {
        _haveSequence = false;
    }
    xSemaphoreGive(_audioMutex);
}

void AirPlayReceiver::rtpTaskWrapper(void* arg) {
    auto* self = static_cast<AirPlayReceiver*>(arg);
    self->receiveRtpLoop();
    xSemaphoreGive(self->_rtpDone);
    vTaskSuspend(nullptr);
}

void AirPlayReceiver::playbackTaskWrapper(void* arg) {
    auto* self = static_cast<AirPlayReceiver*>(arg);
    while (self->_audioRunning.load() && !self->_abort.load()) {
        if (!self->playNextFrame()) {
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    xSemaphoreGive(self->_playDone);
    vTaskSuspend(nullptr);
}

void AirPlayReceiver::receiveRtpLoop() {
    uint32_t lastPacketMs = millis();
    while (_audioRunning.load() && !_abort.load()) {
        pollfd fds[3] = {
            {_udpSockets[0], POLLIN, 0},
            {_udpSockets[1], POLLIN, 0},
            {_udpSockets[2], POLLIN, 0}
        };
        int res = poll(fds, 3, 10);
        if (res > 0) {
            for (size_t i = 0; i < 3; ++i) {
                if (fds[i].revents & POLLIN) {
                    if (receiveRtpPacket(i)) lastPacketMs = millis();
                }
            }
        }
        if (_recording && (millis() - lastPacketMs > 20000)) {
            log_w("[AirPlay] RTP stream idle timeout");
            _abort.store(true);
            break;
        }
    }
}

void AirPlayReceiver::requestResend(uint16_t firstSeq, uint16_t count) {
    if (_peerControlPort == 0 || count == 0 || count > BUFFER_FRAMES) return;
    uint8_t req[8] = {0x80, 0xD5, 0x00, 0x01,
                      uint8_t(firstSeq >> 8), uint8_t(firstSeq & 0xFF),
                      uint8_t(count >> 8), uint8_t(count & 0xFF)};
    sockaddr_in target = _peerAddr;
    target.sin_port = htons(_peerControlPort);
    sendto(_udpSockets[1], req, sizeof(req), MSG_DONTWAIT,
           reinterpret_cast<sockaddr*>(&target), sizeof(target));
}

bool AirPlayReceiver::receiveRtpPacket(size_t socketIdx) {
    uint8_t pkt[1600];
    sockaddr_in from{};
    socklen_t flen = sizeof(from);
    int n = recvfrom(_udpSockets[socketIdx], pkt, sizeof(pkt), MSG_DONTWAIT,
                     reinterpret_cast<sockaddr*>(&from), &flen);
    if (n <= 12) return false;

    uint8_t type = pkt[1] & 0x7F;
    uint8_t* payload = pkt;
    int len = n;

    if (type == 0x56 && len > 16) {
        // Retransmitted RTP audio packet
        payload += 4;
        len -= 4;
        type = payload[1] & 0x7F;
    }
    if (type != 0x60) return true; // Ignore sync/timing keepalives smoothly

    uint16_t seq = readBe16(payload + 2);
    uint32_t ts = readBe32(payload + 4);
    payload += 12;
    len -= 12;
    if (len <= 0) return false;

    xSemaphoreTake(_audioMutex, portMAX_DELAY);
    if (!_recording) {
        xSemaphoreGive(_audioMutex);
        return true;
    }

    if (!_haveSequence) {
        _readSeq = seq;
        _latestSeq = uint16_t(seq - 1);
        _haveSequence = true;
    }

    int16_t dist = seqDelta(seq, _readSeq);
    if (dist < 0) {
        xSemaphoreGive(_audioMutex);
        return true;
    }
    if ((size_t)dist >= BUFFER_FRAMES) {
        for (size_t i = 0; i < BUFFER_FRAMES; ++i) _frames[i].ready = false;
        _readSeq = seq;
        _latestSeq = uint16_t(seq - 1);
    }

    if (_encrypted && len >= 16) {
        mbedtls_aes_context aes;
        mbedtls_aes_init(&aes);
        uint8_t iv[16];
        memcpy(iv, _aesIv.data(), 16);
        if (mbedtls_aes_setkey_dec(&aes, _aesKey.data(), 128) == 0) {
            mbedtls_aes_crypt_cbc(&aes, MBEDTLS_AES_DECRYPT, len & ~15, iv, payload, payload);
        }
        mbedtls_aes_free(&aes);
    }

    Frame& slot = _frames[seq % BUFFER_FRAMES];
    slot.ready = false;

    if (_isAlac && _alacDecoder) {
        int outBytes = FRAME_BYTES;
        alac_decode_frame(_alacDecoder, payload, slot.pcm, &outBytes);
        if (outBytes > 0 && outBytes <= (int)FRAME_BYTES) {
            slot.sequence = seq;
            slot.timestamp = ts;
            slot.length = (uint16_t)outBytes;
            slot.ready = true;
        }
    } else if (!_isAlac) {
        // Big-endian L16 stereo PCM -> Little-endian int16_t
        int copyBytes = std::min(len, (int)FRAME_BYTES) & ~3;
        for (int i = 0; i < copyBytes; i += 2) {
            slot.pcm[i] = payload[i + 1];
            slot.pcm[i + 1] = payload[i];
        }
        slot.sequence = seq;
        slot.timestamp = ts;
        slot.length = (uint16_t)copyBytes;
        slot.ready = true;
    }

    int16_t gap = seqDelta(seq, uint16_t(_latestSeq + 1));
    if (gap > 0 && (size_t)gap < BUFFER_FRAMES && (millis() - _resendReqMs > 80)) {
        requestResend(uint16_t(_latestSeq + 1), gap);
        _resendReqMs = millis();
    }
    if (seqDelta(seq, _latestSeq) > 0) _latestSeq = seq;

    xSemaphoreGive(_audioMutex);
    return true;
}

bool AirPlayReceiver::playNextFrame() {
    if (!_audioMutex || !_frames) return false;

    int16_t pcmCopy[FRAME_SAMPLES * 2];
    uint16_t pcmBytes = 0;

    xSemaphoreTake(_audioMutex, portMAX_DELAY);
    if (!_recording || !_haveSequence) {
        xSemaphoreGive(_audioMutex);
        return false;
    }

    int16_t buffered = seqDelta(_latestSeq, _readSeq);
    // Keep ~10 frames (~80ms) prebuffer for smooth glitch-free Wi-Fi playback
    if (buffered < 8) {
        xSemaphoreGive(_audioMutex);
        return false;
    }

    Frame& head = _frames[_readSeq % BUFFER_FRAMES];
    if (head.ready && head.sequence == _readSeq) {
        pcmBytes = head.length;
        memcpy(pcmCopy, head.pcm, pcmBytes);
        head.ready = false;
        _readSeq++;
    } else if (buffered > 20) {
        // Packet skipped despite resend window -> insert silence frame & advance
        pcmBytes = FRAME_BYTES;
        memset(pcmCopy, 0, pcmBytes);
        head.ready = false;
        _readSeq++;
    } else {
        xSemaphoreGive(_audioMutex);
        return false;
    }
    xSemaphoreGive(_audioMutex);

    if (pcmBytes > 0) {
        AudioOut::getInstance().writeStreamSamples(pcmCopy, pcmBytes / sizeof(int16_t), 2);
        return true;
    }
    return false;
}

bool AirPlayReceiver::sendDacpCommand(const char* command) {
    if (_dacpId.empty() || _activeRemote.empty()) return false;

    mdns_result_t* results = nullptr;
    uint16_t dacpPort = 0;
    if (mdns_query_ptr("_dacp", "_tcp", 800, 16, &results) == ESP_OK) {
        for (auto* r = results; r != nullptr; r = r->next) {
            if (r->instance_name && strstr(r->instance_name, _dacpId.c_str()) != nullptr) {
                dacpPort = r->port;
                break;
            }
        }
    }
    mdns_query_results_free(results);
    if (dacpPort == 0) return false;

    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return false;

    sockaddr_in target = _peerAddr;
    target.sin_port = htons(dacpPort);
    bool ok = false;
    if (connect(s, reinterpret_cast<sockaddr*>(&target), sizeof(target)) == 0) {
        std::string req = std::string("GET /ctrl-int/1/") + command + " HTTP/1.0\r\n" +
                          "Active-Remote: " + _activeRemote + "\r\nConnection: close\r\n\r\n";
        ok = sendAll(s, req);
    }
    close(s);
    return ok;
}
