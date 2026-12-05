#include "targets.h"

#if defined(TARGET_RX) && defined(PLATFORM_ESP8266)

#include "HwEscWire.h"
#include <Arduino.h>

namespace HwEscWire
{
static int8_t wirePin = -1;
static uint32_t pinMask;
static volatile uint32_t cyclesPerBit;
static uint32_t isrLatencyCycles;

static const size_t BUF_SIZE = 160;      // longest reply is 105 bytes (+ stray bytes)
static uint8_t rxBuf[BUF_SIZE];
static volatile size_t rxLen;
static volatile bool rxReady;
static bool listening;

static inline uint32_t IRAM_ATTR cycles() { return ESP.getCycleCount(); }

static inline void IRAM_ATTR waitUntil(uint32_t target)
{
    while ((int32_t)(cycles() - target) < 0) {}
}

static inline bool IRAM_ATTR lineHigh() { return (GPI & pinMask) != 0; }

// Receives one packet: called on the falling edge of the first start bit.
static void IRAM_ATTR rxIsr()
{
    uint32_t start = cycles() - isrLatencyCycles;
    const uint32_t bit = cyclesPerBit;
    const uint32_t gap = bit * 20; // 2 idle bytes end the packet
    size_t n = 0;

    if (!rxReady)
    {
        for (;;)
        {
            waitUntil(start + bit / 2);
            if (lineHigh())
                break; // glitch, not a start bit
            uint8_t v = 0;
            for (uint8_t i = 0; i < 8; i++)
            {
                waitUntil(start + bit * (3 + 2 * i) / 2);
                if (lineHigh())
                    v |= (1 << i);
            }
            waitUntil(start + bit * 19 / 2); // middle of the stop bit
            if (n < BUF_SIZE)
                rxBuf[n++] = v;

            // Wait for the next start bit, or give up after an idle gap.
            const uint32_t idleEnd = start + bit * 10 + gap;
            bool next = false;
            while ((int32_t)(cycles() - idleEnd) < 0)
            {
                if (!lineHigh())
                {
                    start = cycles();
                    next = true;
                    break;
                }
            }
            if (!next)
                break;
        }
        if (n)
        {
            rxLen = n;
            rxReady = true;
        }
    }
    GPIEC = pinMask; // drop edges queued while we were busy reading
}

bool begin(int8_t pin, uint32_t baud)
{
    if (pin < 0 || pin > 15)
        return false; // GPIO16 has no open-drain/interrupt support
    end();
    wirePin = pin;
    pinMask = 1UL << pin;
    setBaud(baud);
    GPOS = pinMask;                       // released (high) before switching mode
    pinMode(wirePin, OUTPUT_OPEN_DRAIN);
    GPOS = pinMask;
    clear();
    return true;
}

void end()
{
    if (wirePin < 0)
        return;
    listen(false);
    pinMode(wirePin, INPUT);
    wirePin = -1;
}

void setBaud(uint32_t baud)
{
    const uint32_t cpu = ESP.getCpuFreqMHz() * 1000000UL;
    cyclesPerBit = cpu / baud;
    isrLatencyCycles = ESP.getCpuFreqMHz() * 2; // ~2 us interrupt entry latency
}

void send(const uint8_t *data, size_t len)
{
    if (wirePin < 0)
        return;
    const bool wasListening = listening;
    listen(false);
    clear();

    const uint32_t bit = cyclesPerBit;
    uint32_t saved = xt_rsil(15);
    uint32_t t = cycles();
    for (size_t i = 0; i < len; i++)
    {
        uint8_t v = data[i];
        GPOC = pinMask; // start bit
        t += bit;
        waitUntil(t);
        for (uint8_t b = 0; b < 8; b++)
        {
            if (v & 1)
                GPOS = pinMask;
            else
                GPOC = pinMask;
            v >>= 1;
            t += bit;
            waitUntil(t);
        }
        GPOS = pinMask; // stop bit
        t += bit;
        waitUntil(t);
    }
    xt_wsr_ps(saved);

    if (wasListening)
        listen(true);
}

void listen(bool enable)
{
    if (wirePin < 0 || enable == listening)
        return;
    if (enable)
    {
        GPIEC = pinMask;
        attachInterrupt(digitalPinToInterrupt(wirePin), rxIsr, FALLING);
    }
    else
    {
        detachInterrupt(digitalPinToInterrupt(wirePin));
    }
    listening = enable;
}

size_t available() { return rxReady ? rxLen : 0; }

const uint8_t *packet() { return rxBuf; }

void clear()
{
    rxReady = false;
    rxLen = 0;
}

} // namespace HwEscWire

#endif
