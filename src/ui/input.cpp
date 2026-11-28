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

void Input::DebouncedButton::reset(bool pressed) {
    stablePressed = pressed;
    sampledPressed = pressed;
}

bool Input::DebouncedButton::update(bool pressed, uint32_t nowMs) {
    if (pressed != sampledPressed) {
        sampledPressed = pressed;
        changedAtMs = nowMs;
    }

    if (sampledPressed != stablePressed && nowMs - changedAtMs >= kDebounceMs) {
        stablePressed = sampledPressed;
        return true;
    }
    return false;
}

void Input::syncState() {
    encoderState_ = readEncoderState();
    encoderAccumulator_ = 0;
    // A button already held (such as after waking) is ignored until released.
    selectButton_.reset(digitalRead(board::kEncoderButton) == LOW);
    backButton_.reset(digitalRead(board::kBackButton) == LOW);
    selectConsumed_ = true;
}

bool Input::begin() {
    syncState();
    queue_ = xQueueCreate(32, sizeof(InputEvents));
    return queue_ != nullptr &&
           xTaskCreatePinnedToCore(task, "input", 3072, this, 3, nullptr, 1) == pdPASS;
}

bool Input::take(InputEvents& events) {
    return queue_ != nullptr && xQueueReceive(queue_, &events, 0) == pdPASS;
}

void Input::task(void* context) {
    Input& input = *static_cast<Input*>(context);
    for (;;) {
        if (input.ignoreRequested_) {
            input.ignoreRequested_ = false;
            input.syncState();
        }
        const InputEvents events = input.poll();
        if (events.encoder != 0 || events.select || events.longSelect || events.back) {
            xQueueSend(input.queue_, &events, 0);
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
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

    if (selectButton_.update(digitalRead(board::kEncoderButton) == LOW, now)) {
        if (selectButton_.stablePressed) {
            selectPressedAtMs_ = now;
            selectConsumed_ = false;
        } else if (!selectConsumed_) {
            events.select = true;
            selectConsumed_ = true;
        }
    }
    if (selectButton_.stablePressed && !selectConsumed_ &&
        now - selectPressedAtMs_ >= kLongPressMs) {
        events.longSelect = true;
        selectConsumed_ = true;
    }
    events.back = backButton_.update(digitalRead(board::kBackButton) == LOW, now) &&
                  backButton_.stablePressed;
    return events;
}

}  // namespace ui

