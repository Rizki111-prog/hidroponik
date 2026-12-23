#pragma once

#include <Arduino.h>

/**
 * Modul 7: Buzzer 12mm 5V dengan pola nada unik (non-blocking).
 * - Memakai frekuensi & ritme berbeda untuk tiap kejadian:
 *   * Boot / perangkat hidup: melodi naik 4 nada (C5-E5-G5-C6)
 *   * Relay CH1 ON: 1 nada pendek tegas (A5)
 *   * Relay CH2 ON: 2 nada naik (B5-D6)
 *   * Relay CH3 ON: 3 nada cepat cerah (C6-E6-G6)
 *   * Relay CH4 ON: 3 nada bolak-balik (G5-C6-G5)
 *   * Semua Relay ON: fanfare 4 nada cepat
 * - Bekerja dengan buzzer pasif (beda frekuensi + ritme) maupun buzzer aktif (beda ritme).
 */
class BuzzerModule {
public:
    explicit BuzzerModule(uint8_t pin);

    void begin();
    void update();

    void playBoot();
    void playRelayOn(size_t channelNumber);
    void playRelayOff(size_t channelNumber);
    void playAllRelaysOn();
    void playAllRelaysOff();
    void playTest();

    void setMuted(bool muted);
    bool isMuted() const;
    uint8_t getPin() const;

private:
    struct Note {
        uint16_t freqHz; // 0 = jeda diam
        uint16_t durationMs;
    };

    static constexpr size_t MAX_NOTES = 12;

    void playSequence(const Note* notes, size_t count);
    void stopTone();

    uint8_t pin_;
    bool muted_ = false;
    bool playing_ = false;
    Note queue_[MAX_NOTES];
    size_t queueLen_ = 0;
    size_t currentIdx_ = 0;
    unsigned long stepEndMs_ = 0;
};
