// The ranges the pager can receive, in hertz. These mirror src/radio/frequency.h.
const BANDS = [[300e6, 348e6], [387e6, 464e6], [779e6, 928e6]];

export const FREQUENCY_HELP = "Frequency must be 300–348, 387–464 or 779–928 MHz.";

export function validFrequency(hz) {
  return Number.isInteger(hz) && BANDS.some(([low, high]) => hz >= low && hz <= high);
}
