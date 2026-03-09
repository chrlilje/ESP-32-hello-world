#include <Arduino.h>
#include <SoftwareSerial.h>

// -----------------------------------------------------------------------------
// 433 MHz HC-12 ECHO NODE (ECHO ROLE)
// -----------------------------------------------------------------------------
// This sketch receives line-based messages and echoes each full line back.
// It is intentionally simple so it behaves as a clean communication mirror.
//
// Design goal:
// - Keep app logic transport-agnostic.
// - Keep HC-12 hardware settings in one obvious configuration block.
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

// Built-in LED on many ESP32 dev boards.
static const int LED_PIN = 2;

// Safety cap to avoid unbounded String growth from malformed/noisy data.
static const size_t MAX_LINE_LEN = 256;

// Flush partial line if sender stops before newline.
static const unsigned long IDLE_FLUSH_MS = 200;

// Print health counters at this interval.
static const unsigned long STATS_INTERVAL_MS = 5000;

// -----------------------------------------------------------------------------
// Simple line-transport abstraction.
//
// Echo logic below depends only on this interface. To switch to another
// transport later, provide another implementation with the same methods.
// -----------------------------------------------------------------------------
class ILineTransport
{
public:
    virtual ~ILineTransport() {}
    virtual bool begin() = 0;
    virtual int available() = 0;
    virtual int readByte() = 0;
    virtual size_t writeLine(const String &line) = 0;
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

String buffer = "";
unsigned long lastRxMs = 0;
unsigned long lastStatsMs = 0;
unsigned long ledActivityUntilMs = 0;

uint32_t rxBytes = 0;
uint32_t echoedLines = 0;
uint32_t droppedLines = 0;
uint32_t timeoutFlushes = 0;

void echoAndClearBuffer(ILineTransport &link)
{
    if (buffer.length() == 0)
    {
        return;
    }

    link.writeLine(buffer);

    Serial.print("echo: ");
    Serial.println(buffer);

    echoedLines++;
    buffer = "";

    // Short LED pulse confirms activity while preserving idle state visibility.
    digitalWrite(LED_PIN, HIGH);
    ledActivityUntilMs = millis() + 80;
}

void setup()
{
    Serial.begin(MONITOR_BAUD);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    // Boot blink so hardware startup is visible without a serial monitor.
    digitalWrite(LED_PIN, HIGH);
    delay(120);
    digitalWrite(LED_PIN, LOW);

    bool started = transport.begin();
    if (!started)
    {
        Serial.println("Transport init failed");
        while (true)
        {
            delay(1000);
        }
    }

    Serial.println("433 echo node ready");
    Serial.print("Transport: ");
    Serial.println(transport.name());
    Serial.print("HC-12 RX/TX pins: ");
    Serial.print(HC12Config::RX_PIN);
    Serial.print('/');
    Serial.println(HC12Config::TX_PIN);
    Serial.print("HC-12 baud: ");
    Serial.println(HC12Config::BAUD);
}

void loop()
{
    while (transport.available() > 0)
    {
        int raw = transport.readByte();
        if (raw < 0)
        {
            continue;
        }

        char c = static_cast<char>(raw);
        rxBytes++;
        lastRxMs = millis();

        // Normalize CRLF to LF-only handling.
        if (c == '\r')
        {
            continue;
        }

        if (c == '\n')
        {
            echoAndClearBuffer(transport);
            continue;
        }

        buffer += c;

        // Drop oversize lines to keep memory behavior predictable under noise.
        if (buffer.length() > MAX_LINE_LEN)
        {
            droppedLines++;
            Serial.println("drop: line too long");
            buffer = "";
        }
    }

    // Flush partial line if stream goes idle before newline.
    if (buffer.length() > 0 && lastRxMs > 0 && (millis() - lastRxMs) >= IDLE_FLUSH_MS)
    {
        timeoutFlushes++;
        echoAndClearBuffer(transport);
    }

    // End activity pulse and return LED to idle/off state.
    if (ledActivityUntilMs > 0 && millis() >= ledActivityUntilMs)
    {
        ledActivityUntilMs = 0;
        digitalWrite(LED_PIN, LOW);
    }

    // Periodic stats make long-run reliability observation easy.
    if ((millis() - lastStatsMs) >= STATS_INTERVAL_MS)
    {
        lastStatsMs = millis();
        Serial.print("stats rxBytes=");
        Serial.print(rxBytes);
        Serial.print(" echoedLines=");
        Serial.print(echoedLines);
        Serial.print(" droppedLines=");
        Serial.print(droppedLines);
        Serial.print(" timeoutFlushes=");
        Serial.println(timeoutFlushes);
    }
}
