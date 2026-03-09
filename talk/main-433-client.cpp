#include <Arduino.h>
#include <SoftwareSerial.h>

// -----------------------------------------------------------------------------
// 433 MHz HC-12 CLIENT TEST (TALK ROLE)
// -----------------------------------------------------------------------------
// This sketch sends line-based test payloads to an echo node and waits for the
// same payload back. It prints reliability and latency statistics for each burst.
//
// Design goal:
// - Keep app logic transport-agnostic.
// - Keep HC-12 hardware settings in one obvious configuration block.
// - Keep code easy to adapt to another transport later (Bluetooth, UART, etc.).
// -----------------------------------------------------------------------------

// Serial monitor speed for debug output to the USB console.
static const uint32_t MONITOR_BAUD = 115200;

// --------------------------- HC-12 transport config ---------------------------
// Change only these values when wiring or module configuration changes.
namespace HC12Config
{
    // ESP32 pin receiving data FROM HC-12 TX pin.
    static const int RX_PIN = 16;

    // ESP32 pin transmitting data TO HC-12 RX pin.
    static const int TX_PIN = 17;

    // HC-12 UART speed. Must match the module's configured UART rate.
    static const uint32_t BAUD = 9600;
}

// ------------------------------ Test parameters -------------------------------
// Number of messages per measurement burst.
static const uint32_t TESTS_PER_BURST = 100;

// Delay between bursts so logs are easier to read and compare.
static const unsigned long BURST_PAUSE_MS = 1000;

// Maximum wait time for one echo response.
static const unsigned long RESPONSE_TIMEOUT_MS = 1500;

// Upper safety bound for one received line.
static const size_t MAX_LINE_LEN = 300;

// -----------------------------------------------------------------------------
// Simple line-transport abstraction.
//
// App/test logic below uses only this contract. Replacing HC-12 later means
// implementing this interface for another medium and swapping one object.
// -----------------------------------------------------------------------------
class ILineTransport
{
public:
    virtual ~ILineTransport() {}
    virtual bool begin() = 0;
    virtual int available() = 0;
    virtual int readByte() = 0;
    virtual size_t writeLine(const String &line) = 0;
    virtual void clearInput() = 0;
    virtual const char *name() const = 0;
};

class HC12SoftSerialTransport : public ILineTransport
{
public:
    HC12SoftSerialTransport(int rxPin, int txPin, uint32_t baud)
        : serial(), rxPin(rxPin), txPin(txPin), baud(baud)
    {
    }

    bool begin() override
    {
        // ESP32 SoftwareSerial begin format from EspSoftwareSerial.
        serial.begin(baud, SWSERIAL_8N1, rxPin, txPin, false);
        return true;
    }

    int available() override
    {
        return serial.available();
    }

    int readByte() override
    {
        return serial.read();
    }

    size_t writeLine(const String &line) override
    {
        size_t bytes = 0;
        bytes += serial.print(line);
        bytes += serial.print('\n');
        return bytes;
    }

    void clearInput() override
    {
        while (serial.available())
        {
            serial.read();
        }
    }

    const char *name() const override
    {
        return "HC-12 SoftSerial";
    }

private:
    SoftwareSerial serial;
    int rxPin;
    int txPin;
    uint32_t baud;
};

HC12SoftSerialTransport transport(HC12Config::RX_PIN, HC12Config::TX_PIN, HC12Config::BAUD);

uint32_t seq = 0;
unsigned long nextBurstMs = 0;

bool waitForLine(ILineTransport &link, String &response, unsigned long timeoutMs)
{
    response = "";
    unsigned long startedMs = millis();

    while ((millis() - startedMs) < timeoutMs)
    {
        while (link.available() > 0)
        {
            int raw = link.readByte();
            if (raw < 0)
            {
                continue;
            }

            char c = static_cast<char>(raw);

            // Ignore CR, handle LF as line delimiter.
            if (c == '\r')
            {
                continue;
            }

            if (c == '\n')
            {
                return response.length() > 0;
            }

            response += c;

            // Guard against runaway line growth on noisy links.
            if (response.length() >= MAX_LINE_LEN)
            {
                return true;
            }
        }

        delay(1);
    }

    return false;
}

void runBurstTest(ILineTransport &link)
{
    uint32_t sentCount = 0;
    uint32_t okCount = 0;
    uint32_t timeoutCount = 0;
    uint32_t mismatchCount = 0;

    unsigned long minRttMs = 0;
    unsigned long maxRttMs = 0;
    unsigned long sumRttMs = 0;

    unsigned long burstStartMs = millis();

    for (uint32_t i = 0; i < TESTS_PER_BURST; i++)
    {
        seq++;
        String payload = "s=" + String(seq);

        // Keep the receive side clean so we compare only current request/response.
        link.clearInput();

        unsigned long sendStartMs = millis();
        link.writeLine(payload);
        sentCount++;

        String response;
        bool gotResponse = waitForLine(link, response, RESPONSE_TIMEOUT_MS);

        if (!gotResponse)
        {
            timeoutCount++;
            continue;
        }

        if (response != payload)
        {
            mismatchCount++;
            continue;
        }

        unsigned long rttMs = millis() - sendStartMs;
        okCount++;
        sumRttMs += rttMs;

        if (minRttMs == 0 || rttMs < minRttMs)
        {
            minRttMs = rttMs;
        }

        if (rttMs > maxRttMs)
        {
            maxRttMs = rttMs;
        }
    }

    unsigned long elapsedMs = millis() - burstStartMs;
    unsigned long avgRttMs = (okCount > 0) ? (sumRttMs / okCount) : 0;

    Serial.print("burst n=");
    Serial.print(TESTS_PER_BURST);
    Serial.print(" sent=");
    Serial.print(sentCount);
    Serial.print(" ok=");
    Serial.print(okCount);
    Serial.print(" timeout=");
    Serial.print(timeoutCount);
    Serial.print(" mismatch=");
    Serial.print(mismatchCount);
    Serial.print(" elapsed_ms=");
    Serial.print(elapsedMs);

    if (okCount > 0)
    {
        Serial.print(" rtt_ms(min/avg/max)=");
        Serial.print(minRttMs);
        Serial.print('/');
        Serial.print(avgRttMs);
        Serial.print('/');
        Serial.print(maxRttMs);
    }

    Serial.println();
}

void setup()
{
    Serial.begin(MONITOR_BAUD);

    bool started = transport.begin();
    if (!started)
    {
        Serial.println("Transport init failed");
        while (true)
        {
            delay(1000);
        }
    }

    Serial.println("433 client ready");
    Serial.print("Transport: ");
    Serial.println(transport.name());
    Serial.print("HC-12 RX/TX pins: ");
    Serial.print(HC12Config::RX_PIN);
    Serial.print('/');
    Serial.println(HC12Config::TX_PIN);
    Serial.print("HC-12 baud: ");
    Serial.println(HC12Config::BAUD);
    Serial.print("Tests per burst: ");
    Serial.println(TESTS_PER_BURST);

    nextBurstMs = millis();
}

void loop()
{
    if (millis() >= nextBurstMs)
    {
        runBurstTest(transport);
        nextBurstMs = millis() + BURST_PAUSE_MS;
    }
}
