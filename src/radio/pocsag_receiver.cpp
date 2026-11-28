#include "pocsag_receiver.h"

#include <driver/gpio.h>

#include "board/pins.h"

namespace radio {

namespace {

constexpr uint8_t kWriteBurst = 0x40U;
constexpr uint8_t kReadSingle = 0x80U;
constexpr uint8_t kReadBurst = 0xC0U;

constexpr uint8_t kIocfg2 = 0x00U;
constexpr uint8_t kIocfg0 = 0x02U;
constexpr uint8_t kFifothr = 0x03U;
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
constexpr uint8_t kMcsm0 = 0x18U;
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

constexpr uint8_t kSres = 0x30U;
constexpr uint8_t kScal = 0x33U;
constexpr uint8_t kSrx = 0x34U;
constexpr uint8_t kSidle = 0x36U;
constexpr uint8_t kSfrx = 0x3AU;

struct RegisterValue {
    uint8_t address;
    uint8_t value;
};

// 438.800 MHz, 2-FSK, 1199.5 baud, ~4.36 kHz deviation and
// 58.0 kHz receiver bandwidth with a 26 MHz CC1101 crystal.
constexpr RegisterValue kPocsag512Profile[] = {
    {kIocfg2, 0x2E}, {kIocfg0, 0x0D}, {kFifothr, 0x47},
    {kPktlen, 0xFF}, {kPktctrl1, 0x04}, {kPktctrl0, 0x32},
    {kFsctrl1, 0x06}, {kFsctrl0, 0x00},
    {kFreq2, 0x10}, {kFreq1, 0xE0}, {kFreq0, 0x7E},
    {kMdmcfg4, 0xF5}, {kMdmcfg3, 0x83}, {kMdmcfg2, 0x00},
    {kMdmcfg1, 0x02}, {kMdmcfg0, 0x00}, {kDeviatn, 0x13},
    {kMcsm0, 0x18}, {kFoccfg, 0x16}, {kBscfg, 0x6C},
    {kAgcctrl2, 0x07}, {kAgcctrl1, 0x00}, {kAgcctrl0, 0x91},
    {kWorctrl, 0xFB}, {kFrend1, 0x56}, {kFrend0, 0x10},
    {kFscal3, 0xE9}, {kFscal2, 0x2A}, {kFscal1, 0x00}, {kFscal0, 0x1F},
    {kTest2, 0x81}, {kTest1, 0x35}, {kTest0, 0x09},
};

}  // namespace

PocsagReceiver* PocsagReceiver::instance_ = nullptr;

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
    for (const RegisterValue& reg : kPocsag512Profile) writeRegister(reg.address, reg.value);
    strobe(kSfrx);
    strobe(kScal);
    delay(2);
    strobe(kSrx);
}

bool PocsagReceiver::begin(SPIClass& spi) {
    spi_ = &spi;
    pinMode(board::kCc1101Cs, OUTPUT);
    digitalWrite(board::kCc1101Cs, HIGH);
    pinMode(board::kCc1101Gdo0, INPUT);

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
    instance_ = this;
    attachInterrupt(digitalPinToInterrupt(board::kCc1101Gdo0), onGdoEdge, CHANGE);
    ready_ = true;
    return true;
}

void IRAM_ATTR PocsagReceiver::onGdoEdge() {
    if (instance_ != nullptr) instance_->captureEdge();
}

void IRAM_ATTR PocsagReceiver::captureEdge() {
    const uint16_t head = edgeHead_;
    const uint16_t next = static_cast<uint16_t>((head + 1U) & (kEdgeBufferSize - 1U));
    if (next == edgeTail_) {
        edgeOverflows_ = edgeOverflows_ + 1U;
        return;
    }
    edges_[head].timestampUs = micros();
    edges_[head].level = gpio_get_level(board::kCc1101Gdo0) != 0;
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
        ++edgeCount_;
        lastEdgeUs_ = edge.timestampUs;
        // Return each page at once so a later one cannot overwrite it.
        if (edgeDecoder_.feedEdge(edge.timestampUs, edge.level, stream_, completed)) return true;
    }
    // Only advance if no edge is waiting and the clock reading is not stale.
    if (static_cast<int32_t>(nowUs - lastEdgeUs_) <= 0) return false;
    return edgeDecoder_.advance(nowUs, stream_, completed);
}

}  // namespace radio
