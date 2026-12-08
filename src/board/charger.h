#pragma once

// The BQ25896 battery charger, used only for shipping mode: it disconnects the
// battery, leaving the pager completely unpowered. Connecting USB reconnects it;
// the board has no button wired to the charger's QON input that would. Call beginBattery() first,
// which starts the shared I2C bus.
namespace board {

// Whether USB or another supply is attached. Returns false if the charger could
// not be read.
bool readExternalPower(bool& present);

// Disconnect the battery. On battery power this cuts the supply at once, so a
// caller that is still running shortly afterwards should cancel the request.
bool enterShippingMode();

// Reconnect the battery if a disconnect is still requested. Returns true if one
// was cancelled.
bool cancelShippingMode();

}  // namespace board
