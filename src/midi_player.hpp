#pragma once

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

namespace lc {

class MidiPlayer {
public:
    ~MidiPlayer() { stop(); }

    bool load(const std::string& path) {
        stop();
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) return false;
        std::streamsize sz = f.tellg();
        if (sz < 14) return false;
        f.seekg(0, std::ios::beg);
        std::vector<uint8_t> data(static_cast<size_t>(sz));
        if (!f.read(reinterpret_cast<char*>(data.data()), sz)) return false;
        return parseSmf(data);
    }

    bool start() {
        if (m_events.empty()) return false;
        stopPlaybackOnly();
        m_stopFlag.store(false);
        m_paused.store(false);
        m_thread = std::thread([this]() { runLoop(); });
        return true;
    }

    void setPaused(bool paused) {
        m_paused.store(paused);
    }

    bool isPaused() const {
        return m_paused.load();
    }

    void stop() {
        stopPlaybackOnly();
        m_events.clear();
    }

    size_t eventCount() const { return m_events.size(); }

private:
    struct MidiEvent {
        uint64_t tick = 0;
        uint32_t order = 0;
        bool isTempo = false;
        uint32_t tempoUs = 500000;
        uint32_t shortMsg = 0;
    };

    static uint16_t rd16(const uint8_t* p) {
        return static_cast<uint16_t>((p[0] << 8) | p[1]);
    }
    static uint32_t rd32(const uint8_t* p) {
        return (static_cast<uint32_t>(p[0]) << 24) |
               (static_cast<uint32_t>(p[1]) << 16) |
               (static_cast<uint32_t>(p[2]) << 8)  |
                static_cast<uint32_t>(p[3]);
    }
    static bool rdVarLen(const uint8_t* data, size_t end, size_t& pos, uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4 && pos < end; ++i) {
            uint8_t b = data[pos++];
            out = (out << 7) | (b & 0x7Fu);
            if ((b & 0x80u) == 0) return true;
        }
        return false;
    }

    bool parseSmf(const std::vector<uint8_t>& d) {
        if (d.size() < 14 || d[0] != 'M' || d[1] != 'T' || d[2] != 'h' || d[3] != 'd') return false;
        uint32_t hdrLen = rd32(d.data() + 4);
        if (hdrLen < 6 || 8 + hdrLen > d.size()) return false;
        uint16_t nTracks = rd16(d.data() + 10);
        uint16_t division = rd16(d.data() + 12);
        if (division == 0 || (division & 0x8000u)) return false;
        m_tpqn = division;

        m_events.clear();
        size_t pos = 8 + hdrLen;
        uint32_t seqOrder = 0;

        for (uint16_t t = 0; t < nTracks && pos + 8 <= d.size(); ++t) {
            if (d[pos] != 'M' || d[pos+1] != 'T' || d[pos+2] != 'r' || d[pos+3] != 'k') break;
            uint32_t trkLen = rd32(d.data() + pos + 4);
            size_t trkStart = pos + 8;
            size_t trkEnd = std::min(d.size(), trkStart + static_cast<size_t>(trkLen));
            pos = trkEnd;

            size_t p = trkStart;
            uint64_t tick = 0;
            uint8_t runningStatus = 0;

            while (p < trkEnd) {
                uint32_t delta = 0;
                if (!rdVarLen(d.data(), trkEnd, p, delta)) break;
                tick += delta;
                if (p >= trkEnd) break;

                uint8_t status = d[p];
                if (status & 0x80u) {
                    ++p;
                    if (status < 0xF0u) runningStatus = status;
                } else {
                    status = runningStatus;
                }
                if (status == 0) break;

                if (status == 0xFFu) {
                    if (p >= trkEnd) break;
                    uint8_t metaType = d[p++];
                    uint32_t mLen = 0;
                    if (!rdVarLen(d.data(), trkEnd, p, mLen)) break;
                    if (metaType == 0x51u && mLen == 3 && p + 3 <= trkEnd) {
                        uint32_t us = (static_cast<uint32_t>(d[p]) << 16) |
                                      (static_cast<uint32_t>(d[p+1]) << 8) |
                                       static_cast<uint32_t>(d[p+2]);
                        if (us > 0) m_events.push_back({tick, seqOrder++, true, us, 0});
                    }
                    p = std::min(trkEnd, p + static_cast<size_t>(mLen));
                } else if (status == 0xF0u || status == 0xF7u) {
                    uint32_t sLen = 0;
                    if (!rdVarLen(d.data(), trkEnd, p, sLen)) break;
                    p = std::min(trkEnd, p + static_cast<size_t>(sLen));
                } else {
                    uint8_t hi = status & 0xF0u;
                    int dataBytes = (hi == 0xC0u || hi == 0xD0u) ? 1 : 2;
                    if (p + dataBytes > trkEnd) break;
                    uint8_t b1 = d[p++];
                    uint8_t b2 = (dataBytes == 2) ? d[p++] : 0;
                    uint32_t msg = static_cast<uint32_t>(status) |
                                   (static_cast<uint32_t>(b1) << 8) |
                                   (static_cast<uint32_t>(b2) << 16);
                    m_events.push_back({tick, seqOrder++, false, 0, msg});
                }
            }
        }

        std::sort(m_events.begin(), m_events.end(), [](const MidiEvent& a, const MidiEvent& b) {
            if (a.tick != b.tick) return a.tick < b.tick;
            return a.order < b.order;
        });
        return !m_events.empty();
    }

    void stopPlaybackOnly() {
        m_stopFlag.store(true);
        if (m_thread.joinable()) m_thread.join();
    }

    void runLoop() {
        HMIDIOUT hmo = nullptr;
        if (midiOutOpen(&hmo, MIDI_MAPPER, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            return;
        }
        // Set full synth volume
        midiOutSetVolume(hmo, 0xFFFFFFFFu);

        while (!m_stopFlag.load()) {
            uint32_t tempoUs = 500000; // default 120 BPM
            uint64_t lastTick = 0;
            auto nextTime = std::chrono::steady_clock::now();

            for (const auto& ev : m_events) {
                if (m_stopFlag.load()) break;
                if (m_paused.load()) {
                    silenceAllChannels(hmo);
                    auto pauseStart = std::chrono::steady_clock::now();
                    while (m_paused.load() && !m_stopFlag.load()) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(15));
                    }
                    if (m_stopFlag.load()) break;
                    nextTime += (std::chrono::steady_clock::now() - pauseStart);
                }
                if (ev.tick > lastTick) {
                    uint64_t dtTicks = ev.tick - lastTick;
                    double dtUs = (static_cast<double>(dtTicks) * static_cast<double>(tempoUs)) /
                                  static_cast<double>(m_tpqn);
                    nextTime += std::chrono::microseconds(static_cast<int64_t>(dtUs));
                    lastTick = ev.tick;

                    while (!m_stopFlag.load()) {
                        if (m_paused.load()) {
                            silenceAllChannels(hmo);
                            auto pauseStart = std::chrono::steady_clock::now();
                            while (m_paused.load() && !m_stopFlag.load()) {
                                std::this_thread::sleep_for(std::chrono::milliseconds(15));
                            }
                            if (m_stopFlag.load()) break;
                            nextTime += (std::chrono::steady_clock::now() - pauseStart);
                        }
                        auto now = std::chrono::steady_clock::now();
                        if (now >= nextTime) break;
                        auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(nextTime - now);
                        std::this_thread::sleep_for(std::min(rem, std::chrono::milliseconds(15)));
                    }
                    if (m_stopFlag.load()) break;
                }
                if (ev.isTempo) {
                    tempoUs = ev.tempoUs;
                } else {
                    midiOutShortMsg(hmo, ev.shortMsg);
                }
            }

            // All notes off before looping cleanly
            silenceAllChannels(hmo);
            if (!m_stopFlag.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(150));
            }
        }

        midiOutReset(hmo);
        midiOutClose(hmo);
    }

    static void silenceAllChannels(HMIDIOUT hmo) {
        for (uint32_t ch = 0; ch < 16; ++ch) {
            midiOutShortMsg(hmo, (0xB0u | ch) | (123u << 8)); // All Notes Off
            midiOutShortMsg(hmo, (0xB0u | ch) | (120u << 8)); // All Sound Off
        }
    }

    uint16_t m_tpqn = 192;
    std::vector<MidiEvent> m_events;
    std::atomic<bool> m_stopFlag{true};
    std::atomic<bool> m_paused{false};
    std::thread m_thread;
};

} // namespace lc
