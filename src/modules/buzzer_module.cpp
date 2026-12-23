#include "modules/buzzer_module.h"

BuzzerModule::BuzzerModule(uint8_t pin) : pin_(pin) {}

void BuzzerModule::begin() {
    pinMode(pin_, OUTPUT);
    digitalWrite(pin_, LOW);
    Serial.printf("[Buzzer] Init pada GPIO%u\n", pin_);
}

void BuzzerModule::stopTone() {
    noTone(pin_);
    digitalWrite(pin_, LOW);
}

void BuzzerModule::playSequence(const Note* notes, size_t count) {
    if (muted_ || notes == nullptr || count == 0) {
        return;
    }
    if (count > MAX_NOTES) {
        count = MAX_NOTES;
    }
    for (size_t i = 0; i < count; ++i) {
        queue_[i] = notes[i];
    }
    queueLen_ = count;
    currentIdx_ = 0;
    playing_ = true;

    const Note& first = queue_[0];
    if (first.freqHz > 0) {
        tone(pin_, first.freqHz);
    } else {
        stopTone();
    }
    stepEndMs_ = millis() + first.durationMs;
}

void BuzzerModule::update() {
    if (!playing_) {
        return;
    }
    unsigned long now = millis();
    if (static_cast<long>(now - stepEndMs_) < 0) {
        return;
    }

    ++currentIdx_;
    if (currentIdx_ >= queueLen_) {
        stopTone();
        playing_ = false;
        return;
    }

    const Note& next = queue_[currentIdx_];
    if (next.freqHz > 0) {
        tone(pin_, next.freqHz);
    } else {
        stopTone();
    }
    stepEndMs_ = now + next.durationMs;
}

void BuzzerModule::playBoot() {
    // Melodi startup naik (C5 -> E5 -> G5 -> C6)
    static constexpr Note MELODY[] = {
        {523, 95}, {0, 30},
        {659, 95}, {0, 30},
        {784, 95}, {0, 30},
        {1047, 180},
    };
    playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
}

void BuzzerModule::playRelayOn(size_t channelNumber) {
    switch (channelNumber) {
        case 1: {
            // CH1 (Pompa Nutrisi): 1 nada tegas A5
            static constexpr Note MELODY[] = {
                {880, 150},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 2: {
            // CH2 (Pompa Sirkulasi): 2 nada naik B5 -> D6
            static constexpr Note MELODY[] = {
                {988, 90}, {0, 40},
                {1175, 110},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 3: {
            // CH3 (Grow Light): 3 nada cerah naik C6 -> E6 -> G6
            static constexpr Note MELODY[] = {
                {1047, 70}, {0, 35},
                {1319, 70}, {0, 35},
                {1568, 110},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 4: {
            // CH4 (Kipas / Exhaust): pola 3 nada G5 -> C6 -> G5
            static constexpr Note MELODY[] = {
                {784, 75}, {0, 35},
                {1047, 90}, {0, 35},
                {784, 110},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        default: {
            static constexpr Note MELODY[] = {
                {1000, 120},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
    }
}

void BuzzerModule::playRelayOff(size_t channelNumber) {
    switch (channelNumber) {
        case 1: {
            // CH1 OFF (Pompa Nutrisi): 2 nada turun pendek-panjang A5 -> E5
            static constexpr Note MELODY[] = {
                {880, 70}, {0, 35},
                {659, 160},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 2: {
            // CH2 OFF (Pompa Sirkulasi): 3 nada turun D6 -> B5 -> G5
            static constexpr Note MELODY[] = {
                {1175, 80}, {0, 35},
                {988, 80}, {0, 35},
                {784, 130},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 3: {
            // CH3 OFF (Grow Light): 3 nada turun cepat G6 -> E6 -> C6
            static constexpr Note MELODY[] = {
                {1568, 65}, {0, 30},
                {1319, 65}, {0, 30},
                {1047, 140},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        case 4: {
            // CH4 OFF (Kipas / Exhaust): 3 nada turun rendah C6 -> G5 -> E5
            static constexpr Note MELODY[] = {
                {1047, 70}, {0, 35},
                {784, 70}, {0, 35},
                {659, 160},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
        default: {
            static constexpr Note MELODY[] = {
                {600, 140},
            };
            playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
            break;
        }
    }
}

void BuzzerModule::playAllRelaysOn() {
    // Semua Relay ON: fanfare cepat 4 nada naik
    static constexpr Note MELODY[] = {
        {587, 65}, {0, 25},
        {880, 65}, {0, 25},
        {1175, 65}, {0, 25},
        {1760, 150},
    };
    playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
}

void BuzzerModule::playAllRelaysOff() {
    // Semua Relay OFF: 4 nada turun A6 -> D6 -> A5 -> D5
    static constexpr Note MELODY[] = {
        {1760, 65}, {0, 25},
        {1175, 65}, {0, 25},
        {880, 65}, {0, 25},
        {587, 170},
    };
    playSequence(MELODY, sizeof(MELODY) / sizeof(MELODY[0]));
}

void BuzzerModule::playTest() {
    playBoot();
}

void BuzzerModule::setMuted(bool muted) {
    muted_ = muted;
    if (muted_) {
        stopTone();
        playing_ = false;
    }
}

bool BuzzerModule::isMuted() const {
    return muted_;
}

uint8_t BuzzerModule::getPin() const {
    return pin_;
}
