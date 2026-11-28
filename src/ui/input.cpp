#include "input.h"

#include "board/pins.h"

namespace ui {

namespace {

constexpr uint32_t kDebounceMs = 25;

// Ben Buxton-style full-step quadrature transition table. Invalid/bouncing
// transitions contribute zero and valid transitions accumulate to one detent.
constexpr int8_t kEncoderTransitions[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0,
};

uint8_t readEncoderState() {
    return (digitalRead(board::kEncoderA) == HIGH ? 2U : 0U) |
           (digitalRead(board::kEncoderB) == HIGH ? 1U : 0U);
}

}  // namespace

bool Input::DebouncedButton::update(bool pressed, uint32_t nowMs) {
    if (pressed != sampledPressed) {
        sampledPressed = pressed;
        changedAtMs = nowMs;
    }

    if (sampledPressed != stablePressed && nowMs - changedAtMs >= kDebounceMs) {
        stablePressed = sampledPressed;
        return stablePressed;
    }
    return false;
}

void Input::begin() {
    encoderState_ = readEncoderState();
    encoderAccumulator_ = 0;
}

InputEvents Input::poll() {
    InputEvents events;
    const uint32_t now = millis();

    const uint8_t currentState = readEncoderState();
    if (currentState != encoderState_) {
        const uint8_t transition = static_cast<uint8_t>((encoderState_ << 2U) | currentState);
        encoderAccumulator_ += kEncoderTransitions[transition];
        encoderState_ = currentState;

        if (encoderAccumulator_ >= 4) {
            events.encoder = 1;
            encoderAccumulator_ = 0;
        } else if (encoderAccumulator_ <= -4) {
            events.encoder = -1;
            encoderAccumulator_ = 0;
        }
    }

    events.select = selectButton_.update(digitalRead(board::kEncoderButton) == LOW, now);
    events.back = backButton_.update(digitalRead(board::kBackButton) == LOW, now);
    return events;
}

}  // namespace ui

