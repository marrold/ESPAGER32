#include "pocsag_receiver.h"

#include <driver/gpio.h>
#include <esp_timer.h>
#include <hal/gpio_ll.h>

#include "board/pins.h"
#include "frequency.h"

namespace radio {

namespace {

constexpr uint8_t kWriteBurst = 0x40U;
constexpr uint8_t kReadSingle = 0x80U;
constexpr uint8_t kReadBurst = 0xC0U;

constexpr uint8_t kIocfg2 = 0x00U;
constexpr uint8_t kIocfg0 = 0x02U;
constexpr uint8_t kFifothr = 0x03U;
constexpr uint8_t kSync1 = 0x04U;
constexpr uint8_t kSync0 = 0x05U;
constexpr uint8_t kPktlen = 0x06U;
constexpr uint8_t kPktctrl1 = 0x07U;
constexpr uint8_t kPktctrl0 = 0x08U;
constexpr uint8_t kFsctrl1 = 0x0BU;
constexpr uint8_t kFsctrl0 = 0x0CU;
constexpr uint8_t kFreq2 = 0x0DU;
constexpr uint8_t kFreq1 = 0x0EU;
constexpr uint8_t kFreq0 = 0x0FU;
constexpr uint8_t kMdmcfg4 = 0x10U;
constexpr uint8_t kMdmcfg3 = 0x11U;
constexpr uint8_t kMdmcfg2 = 0x12U;
constexpr uint8_t kMdmcfg1 = 0x13U;
constexpr uint8_t kMdmcfg0 = 0x14U;
constexpr uint8_t kDeviatn = 0x15U;
constexpr uint8_t kMcsm2 = 0x16U;
constexpr uint8_t kMcsm0 = 0x18U;
constexpr uint8_t kWorevt1 = 0x1EU;
constexpr uint8_t kWorevt0 = 0x1FU;
constexpr uint8_t kFoccfg = 0x19U;
constexpr uint8_t kBscfg = 0x1AU;
constexpr uint8_t kAgcctrl2 = 0x1BU;
constexpr uint8_t kAgcctrl1 = 0x1CU;
constexpr uint8_t kAgcctrl0 = 0x1DU;
constexpr uint8_t kWorctrl = 0x20U;
constexpr uint8_t kFrend1 = 0x21U;
constexpr uint8_t kFrend0 = 0x22U;
constexpr uint8_t kFscal3 = 0x23U;
constexpr uint8_t kFscal2 = 0x24U;
constexpr uint8_t kFscal1 = 0x25U;
constexpr uint8_t kFscal0 = 0x26U;
constexpr uint8_t kTest2 = 0x2CU;
constexpr uint8_t kTest1 = 0x2DU;
constexpr uint8_t kTest0 = 0x2EU;

constexpr uint8_t kPartnum = 0x30U;
constexpr uint8_t kVersion = 0x31U;
constexpr uint8_t kRssi = 0x34U;
constexpr uint8_t kMarcstate = 0x35U;
constexpr uint8_t kRxbytes = 0x3BU;
constexpr uint8_t kRxFifo = 0x3FU;
constexpr uint8_t kStateReceive = 0x0DU;
constexpr uint32_t kSyncHalf = 0x7CD2U;  // First half of the POCSAG sync word.

constexpr uint8_t kSres = 0x30U;
constexpr uint8_t kScal = 0x33U;
constexpr uint8_t kSrx = 0x34U;
constexpr uint8_t kSidle = 0x36U;
constexpr uint8_t kSfrx = 0x3AU;
constexpr uint8_t kSwor = 0x38U;
constexpr uint8_t kSworrst = 0x3CU;

// Wake-on-radio and data rate settings depend on the speed: see baud.h.
// How often to measure during a transmission.
constexpr uint32_t kSignalSampleMs = 20U;

struct RegisterValue {
    uint8_t address;
    uint8_t value;
};

// 2-FSK, ~4.36 kHz deviation and 58.0 kHz receiver bandwidth with a 26 MHz
// CC1101 crystal. The data rate (MDMCFG4/3) is set from baud.h. The frequency and the settings that depend on it
// (FSCAL2 and TEST0) are set separately.
constexpr RegisterValue kPocsagProfile[] = {
    {kIocfg2, 0x2E}, {kIocfg0, 0x0D}, {kFifothr, 0x47},
    {kPktlen, 0xFF}, {kPktctrl1, 0x04}, {kPktctrl0, 0x32},
    {kFsctrl1, 0x06}, {kFsctrl0, 0x00},
    {kMdmcfg4, 0xF5}, {kMdmcfg3, 0x83}, {kMdmcfg2, 0x00},
    {kMdmcfg1, 0x02}, {kMdmcfg0, 0x00}, {kDeviatn, 0x13},
    {kMcsm2, 0x07}, {kMcsm0, 0x18}, {kFoccfg, 0x16}, {kBscfg, 0x6C},
    {kAgcctrl2, 0x07}, {kAgcctrl1, 0x00}, {kAgcctrl0, 0x91},
    {kWorctrl, 0xFB}, {kFrend1, 0x56}, {kFrend0, 0x10},
    {kFscal3, 0xE9}, {kFscal1, 0x00}, {kFscal0, 0x1F},
    {kTest2, 0x81}, {kTest1, 0x35},
};

}  // namespace

bool PocsagReceiver::waitReady(uint32_t timeoutUs) const {
    const uint32_t started = micros();
    while (digitalRead(board::kSpiMiso) == HIGH) {
        if (micros() - started >= timeoutUs) return false;
    }
    return true;
}

bool PocsagReceiver::resetChip() {
    spi_->beginTransaction(settings_);
    digitalWrite(board::kCc1101Cs, HIGH);
    delayMicroseconds(5);
    digitalWrite(board::kCc1101Cs, LOW);
    delayMicroseconds(10);
    digitalWrite(board::kCc1101Cs, HIGH);
    delayMicroseconds(45);
    digitalWrite(board::kCc1101Cs, LOW);
    if (!waitReady()) {
        digitalWrite(board::kCc1101Cs, HIGH);
        spi_->endTransaction();
        return false;
    }
    spi_->transfer(kSres);
    const bool ok = waitReady();
    digitalWrite(board::kCc1101Cs, HIGH);
    spi_->endTransaction();
    delay(1);
    return ok;
}

void PocsagReceiver::strobe(uint8_t command) {
    spi_->beginTransaction(settings_);
    digitalWrite(board::kCc1101Cs, LOW);
    if (waitReady()) spi_->transfer(command);
    digitalWrite(board::kCc1101Cs, HIGH);
    spi_->endTransaction();
}

void PocsagReceiver::writeRegister(uint8_t address, uint8_t value) {
    spi_->beginTransaction(settings_);
    digitalWrite(board::kCc1101Cs, LOW);
    if (waitReady()) {
        spi_->transfer(address & ~kWriteBurst);
        spi_->transfer(value);
    }
    digitalWrite(board::kCc1101Cs, HIGH);
    spi_->endTransaction();
}

uint8_t PocsagReceiver::readRegister(uint8_t address, bool status) {
    uint8_t value = 0xFFU;
    spi_->beginTransaction(settings_);
    digitalWrite(board::kCc1101Cs, LOW);
    if (waitReady()) {
        spi_->transfer(address | (status ? kReadBurst : kReadSingle));
        value = spi_->transfer(0U);
    }
    digitalWrite(board::kCc1101Cs, HIGH);
    spi_->endTransaction();
    return value;
}

void PocsagReceiver::configure() {
    strobe(kSidle);
    for (const RegisterValue& reg : kPocsagProfile) writeRegister(reg.address, reg.value);
    const uint32_t word = frequencyWord(frequencyHz_);
    writeRegister(kFreq2, static_cast<uint8_t>(word >> 16U));
    writeRegister(kFreq1, static_cast<uint8_t>(word >> 8U));
    writeRegister(kFreq0, static_cast<uint8_t>(word));
    const BaudProfile rate = baudProfile(baud_);
    writeRegister(kMdmcfg4, rate.mdmcfg4);
    writeRegister(kMdmcfg3, rate.mdmcfg3);
    const bool upper = upperVco(frequencyHz_);
    writeRegister(kFscal2, upper ? 0x2A : 0x0A);
    writeRegister(kTest0, upper ? 0x09 : 0x0B);
    const AntennaSwitch antenna = antennaSwitch(bandFor(frequencyHz_));
    digitalWrite(board::kRfSwitch1, antenna.sw1 ? HIGH : LOW);
    digitalWrite(board::kRfSwitch0, antenna.sw0 ? HIGH : LOW);
    delay(10);  // Let the antenna switch settle.
    strobe(kSfrx);
    strobe(kScal);
    delay(2);
    strobe(kSrx);
}

void PocsagReceiver::setBaud(uint32_t baud) {
    if (!validBaud(baud) || baud == baud_) return;
    baud_ = baud;  // The capture task picks this up for its decoder.
    if (ready_) configure();
}

void PocsagReceiver::setFrequency(uint32_t hz) {
    if (hz == frequencyHz_) return;
    frequencyHz_ = hz;
    if (ready_) configure();
}

bool PocsagReceiver::begin(SPIClass& spi) {
    spi_ = &spi;
    pinMode(board::kCc1101Cs, OUTPUT);
    digitalWrite(board::kCc1101Cs, HIGH);
    pinMode(board::kCc1101Gdo0, INPUT);
    pinMode(board::kCc1101Gdo2, INPUT);

    if (!resetChip()) return false;
    partNumber_ = readRegister(kPartnum, true);
    version_ = readRegister(kVersion, true);
    if (partNumber_ != 0x00U || version_ == 0x00U || version_ == 0xFFU) return false;

    configure();
    stream_.reset();
    edgeDecoder_.reset();
    edgeHead_ = 0;
    edgeTail_ = 0;
    edgeOverflows_ = 0;
    pages_ = xQueueCreate(kPageQueueLength, sizeof(pocsag::Page*));
    if (pages_ == nullptr) return false;
    ready_ = true;
    // The Arduino loop (UI and storage) runs on core 1.
    if (xTaskCreatePinnedToCore(receiveTask, "pocsag", 8192, this, 5, nullptr, 0) != pdPASS) {
        ready_ = false;
    }
    return ready_;
}

bool PocsagReceiver::startCapture() {
    // Called on the receive task so the interrupt is serviced by its core. The
    // IRAM flag keeps edges being captured while flash is written.
    const esp_err_t service = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (service != ESP_OK && service != ESP_ERR_INVALID_STATE) return false;
    return gpio_set_intr_type(board::kCc1101Gdo0, GPIO_INTR_ANYEDGE) == ESP_OK &&
           gpio_isr_handler_add(board::kCc1101Gdo0, onGdoEdge, this) == ESP_OK &&
           gpio_intr_enable(board::kCc1101Gdo0) == ESP_OK;
}

void PocsagReceiver::receiveTask(void* context) {
    PocsagReceiver& receiver = *static_cast<PocsagReceiver*>(context);
    if (!receiver.startCapture()) {
        Serial.println("Error: radio edge capture failed to start");
        receiver.ready_ = false;
        vTaskDelete(nullptr);
    }
    pocsag::Page page;
    uint32_t seen = 0;
    for (;;) {
        // Hand over, or take back, the radio and decoder around sleep.
        if (receiver.pauseRequested_) {
            if (!receiver.paused_) {
                gpio_intr_disable(board::kCc1101Gdo0);
                receiver.paused_ = true;
            }
            vTaskDelay(1);
            continue;
        }
        if (receiver.paused_) {
            receiver.edgeTail_ = receiver.edgeHead_;
            receiver.edgeDecoder_.reset();
            receiver.stream_.reset();
            receiver.inTransmission_ = false;
            gpio_set_intr_type(board::kCc1101Gdo0, GPIO_INTR_ANYEDGE);
            gpio_intr_enable(board::kCc1101Gdo0);
            receiver.paused_ = false;
        }
        while (receiver.update(page)) {
            pocsag::Page* queued = new pocsag::Page(page);
            if (xQueueSend(receiver.pages_, &queued, 0) != pdPASS) {
                delete queued;
                receiver.droppedPages_ = receiver.droppedPages_ + 1U;
            }
        }
        if (receiver.decoderBaud_ != receiver.baud_) {
            receiver.decoderBaud_ = receiver.baud_;
            receiver.edgeDecoder_.setBaud(receiver.decoderBaud_);
            receiver.stream_.reset();
        }
        receiver.inTransmission_ = !receiver.stream_.idle();
        // The decoder's count restarts after sleep; keep a running total.
        const uint32_t count = receiver.stream_.syncCount();
        if (count != seen) {
            receiver.syncs_ = receiver.syncs_ + (count > seen ? count - seen : count);
            seen = count;
            if (count != 0U) receiver.polarity_ = receiver.stream_.inverted() ? 1 : 0;
        }
        vTaskDelay(1);
    }
}

void PocsagReceiver::beginSleepListen(bool inverted, bool dutyCycle) {
    if (!ready_) return;
    pauseRequested_ = true;
    while (!paused_) delay(1);
    sleepInverted_ = inverted;

    const uint16_t sync = static_cast<uint16_t>(inverted ? ~kSyncHalf : kSyncHalf);
    strobe(kSidle);
    writeRegister(kIocfg0, 0x06);    // GDO0 high from sync word to end of packet.
    writeRegister(kPktctrl1, 0x00);  // No status bytes or address check.
    writeRegister(kPktctrl0, 0x02);  // FIFO mode, unlimited length.
    writeRegister(kSync1, static_cast<uint8_t>(sync >> 8U));
    writeRegister(kSync0, static_cast<uint8_t>(sync & 0xFFU));
    writeRegister(kMdmcfg2, 0x01);  // 2-FSK, 15 of 16 sync bits must match.
    dutyCycle_ = dutyCycle;
    if (dutyCycle) {
        // GDO2 rises once 16 bits of preamble are seen. That also holds the
        // receiver on past its timeout until the sync word.
        writeRegister(kIocfg2, 0x08);
        writeRegister(kPktctrl1, 0x80);  // Preamble quality threshold of 16.
        writeRegister(kMcsm2, 0x08);     // Timeout unless preamble or sync found.
        const uint16_t event = baudProfile(baud_).worEvent0;
        writeRegister(kWorevt1, static_cast<uint8_t>(event >> 8U));
        writeRegister(kWorevt0, static_cast<uint8_t>(event & 0xFFU));
        writeRegister(kWorctrl, 0x78);  // Run and calibrate the RC oscillator.
    }
    restartSleepListen();
}

bool PocsagReceiver::awaitSync(IdleHandler onIdle) {
    const uint32_t started = millis();
    const uint32_t wait = baudProfile(baud_).syncWaitMs;
    while (millis() - started < wait) {
        if (digitalRead(board::kCc1101Gdo0) == HIGH) return true;
        onIdle();
        delay(2);
    }
    return false;
}

void PocsagReceiver::restartSleepListen() {
    strobe(kSidle);
    strobe(kSfrx);
    if (dutyCycle_) {
        // Any SPI access wakes the radio, so leave it alone after this.
        strobe(kSworrst);
        strobe(kSwor);
    } else {
        strobe(kSrx);
    }
}

uint8_t PocsagReceiver::receivedBytes() {
    // Errata: this register can change while read, so require two equal values.
    uint8_t value = readRegister(kRxbytes, true);
    for (int attempt = 0; attempt < 5; ++attempt) {
        const uint8_t again = readRegister(kRxbytes, true);
        if (again == value) break;
        value = again;
    }
    return value;
}

bool PocsagReceiver::listen(PageHandler onPage, IdleHandler onIdle) {
    constexpr uint32_t kStalledMs = 300U;
    sleepStream_.beginAfterHalfSync(sleepInverted_);
    signalSum_ = 0;
    signalCount_ = 0;
    pocsag::Page page;
    uint32_t lastDataMs = millis();

    while (!sleepStream_.idle() && millis() - lastDataMs < kStalledMs) {
        const uint8_t status = receivedBytes();
        if ((status & 0x80U) != 0U) {  // Overflow.
            edgeOverflows_ = edgeOverflows_ + 1U;
            break;
        }
        // Errata: do not empty the FIFO while the radio is still filling it.
        uint8_t count = status > 1U ? static_cast<uint8_t>(status - 1U) : 0U;
        if (count > 64U) count = 64U;
        if (count != 0U) {
            uint8_t data[64];
            spi_->beginTransaction(settings_);
            digitalWrite(board::kCc1101Cs, LOW);
            const bool ok = waitReady();
            if (ok) {
                spi_->transfer(kRxFifo | kReadBurst);
                for (uint8_t i = 0; i < count; ++i) data[i] = spi_->transfer(0U);
            }
            digitalWrite(board::kCc1101Cs, HIGH);
            spi_->endTransaction();
            if (!ok) break;
            lastDataMs = millis();
            addSignal(rssiDbm());
            for (uint8_t i = 0; i < count && !sleepStream_.idle(); ++i) {
                for (int bit = 7; bit >= 0 && !sleepStream_.idle(); --bit) {
                    if (sleepStream_.feedBit((data[i] & (1U << bit)) != 0U, page)) {
                        measure(page);
                        onPage(page);
                    }
                }
            }
        }
        onIdle();
        delay(5);
    }

    const bool genuine = sleepStream_.syncCount() != 0U;
    syncs_ = syncs_ + sleepStream_.syncCount();
    restartSleepListen();
    return genuine;
}

void PocsagReceiver::checkSleepListen() {
    if (digitalRead(board::kCc1101Gdo0) == HIGH) return;
    // Reading the state would wake a duty-cycling radio, so just restart it.
    if (dutyCycle_ || marcState() != kStateReceive) restartSleepListen();
}

void PocsagReceiver::endSleepListen() {
    if (!ready_) return;
    dutyCycle_ = false;
    configure();  // Restore the asynchronous profile.
    pauseRequested_ = false;
    while (paused_) delay(1);
}

bool PocsagReceiver::take(pocsag::Page& completed) {
    pocsag::Page* queued = nullptr;
    if (pages_ == nullptr || xQueueReceive(pages_, &queued, 0) != pdPASS) return false;
    completed = *queued;
    delete queued;
    measure(completed);
    return true;
}

void PocsagReceiver::sampleSignal() {
    if (!ready_ || paused_) return;
    const bool active = inTransmission_;
    const bool started = active && !wasInTransmission_;
    wasInTransmission_ = active;
    if (started) {
        signalSum_ = 0;
        signalCount_ = 0;
    }
    if (!active) return;
    const uint32_t now = millis();
    if (!started && now - lastSampleMs_ < kSignalSampleMs) return;
    lastSampleMs_ = now;
    addSignal(rssiDbm());
}

void PocsagReceiver::addSignal(int16_t dbm) {
    if (signalCount_ == UINT16_MAX) return;
    signalSum_ += dbm;
    ++signalCount_;
}

void PocsagReceiver::measure(pocsag::Page& page) const {
    page.rssiDbm =
        signalCount_ == 0U ? 0 : static_cast<int16_t>(signalSum_ / signalCount_);
}

void IRAM_ATTR PocsagReceiver::onGdoEdge(void* receiver) {
    static_cast<PocsagReceiver*>(receiver)->captureEdge();
}

void IRAM_ATTR PocsagReceiver::captureEdge() {
    const uint16_t head = edgeHead_;
    const uint16_t next = static_cast<uint16_t>((head + 1U) & (kEdgeBufferSize - 1U));
    if (next == edgeTail_) {
        edgeOverflows_ = edgeOverflows_ + 1U;
        return;
    }
    // Only IRAM-safe calls here: flash may be busy.
    edges_[head].timestampUs = static_cast<uint32_t>(esp_timer_get_time());
    edges_[head].level = gpio_ll_get_level(&GPIO, board::kCc1101Gdo0) != 0;
    edgeHead_ = next;
}

int16_t PocsagReceiver::rssiDbm() {
    // Two's complement in 0.5 dB steps with a 74 dB offset (data sheet 17.3).
    const int8_t raw = static_cast<int8_t>(readRegister(kRssi, true));
    return static_cast<int16_t>(raw / 2 - 74);
}

uint8_t PocsagReceiver::marcState() {
    return readRegister(kMarcstate, true) & 0x1FU;
}

bool PocsagReceiver::update(pocsag::Page& completed) {
    if (!ready_) return false;
    // Read the clock first: an edge captured after this has a later timestamp.
    const uint32_t nowUs = micros();
    while (edgeTail_ != edgeHead_) {
        const uint16_t tail = edgeTail_;
        const Edge edge{edges_[tail].timestampUs, edges_[tail].level};
        edgeTail_ = static_cast<uint16_t>((tail + 1U) & (kEdgeBufferSize - 1U));
        edgeCount_ = edgeCount_ + 1U;
        lastEdgeUs_ = edge.timestampUs;
        // Return each page at once so a later one cannot overwrite it.
        if (edgeDecoder_.feedEdge(edge.timestampUs, edge.level, stream_, completed)) return true;
    }
    // Only advance if no edge is waiting and the clock reading is not stale.
    if (static_cast<int32_t>(nowUs - lastEdgeUs_) <= 0) return false;
    return edgeDecoder_.advance(nowUs, stream_, completed);
}

}  // namespace radio
