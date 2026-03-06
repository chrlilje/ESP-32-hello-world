#include <Arduino.h>
#include "BluetoothSerial.h"

BluetoothSerial SerialBT;

// Built-in LED on many ESP32 dev boards.
const int LED_PIN = 2;
// Safety limit so input cannot grow forever and fragment heap.
const size_t MAX_LINE_LEN = 256;
// If sender pauses without newline, flush partial line after this idle time.
const unsigned long IDLE_FLUSH_MS = 200;
// Print health counters at this interval.
const unsigned long STATS_INTERVAL_MS = 5000;

String buffer = "";
bool clientWasConnected = false;

unsigned long lastRxMs = 0;
unsigned long lastStatsMs = 0;
unsigned long ledActivityUntilMs = 0;

uint32_t rxBytes = 0;
uint32_t echoedLines = 0;
uint32_t droppedLines = 0;
uint32_t timeoutFlushes = 0;
uint32_t disconnects = 0;

// Echo one completed line and mark short LED activity pulse.
void echoAndClearBuffer()
{
    if (buffer.length() == 0)
    {
        return;
    }

    SerialBT.print(buffer);
    SerialBT.print('\n');

    Serial.print("echo: ");
    Serial.println(buffer);

    echoedLines++;
    buffer = "";

    digitalWrite(LED_PIN, HIGH);
    ledActivityUntilMs = millis() + 80;
}

void setup()
{
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);
    digitalWrite(LED_PIN, LOW);

    // Simple init blink: confirms firmware booted even without serial monitor.
    digitalWrite(LED_PIN, HIGH);
    delay(120);
    digitalWrite(LED_PIN, LOW);

    SerialBT.begin("ESP32_ECHO");

    Serial.println("Echo node ready");
}

void loop()
{
    bool clientConnected = SerialBT.hasClient();

    if (clientConnected && !clientWasConnected)
    {
        Serial.println("Client connected");
        digitalWrite(LED_PIN, HIGH);
    }

    if (!clientConnected && clientWasConnected)
    {
        Serial.println("Client disconnected");
        buffer = "";
        disconnects++;
        digitalWrite(LED_PIN, LOW);
    }

    clientWasConnected = clientConnected;

    while (SerialBT.available())
    {
        char c = SerialBT.read();
        rxBytes++;
        lastRxMs = millis();

        // Normalize CRLF to LF-only handling.
        if (c == '\r')
        {
            continue;
        }

        if (c == '\n')
        {
            echoAndClearBuffer();
            continue;
        }

        buffer += c;

        // Drop oversized line to keep memory usage predictable.
        if (buffer.length() > MAX_LINE_LEN)
        {
            droppedLines++;
            Serial.println("drop: line too long");
            buffer = "";
        }
    }

    // Flush partial line if stream goes idle without newline.
    if (buffer.length() > 0 && lastRxMs > 0 && (millis() - lastRxMs) >= IDLE_FLUSH_MS)
    {
        timeoutFlushes++;
        echoAndClearBuffer();
    }

    // End activity pulse and return LED to connection-state indication.
    if (ledActivityUntilMs > 0 && millis() >= ledActivityUntilMs)
    {
        ledActivityUntilMs = 0;
        if (clientConnected)
        {
            digitalWrite(LED_PIN, HIGH);
        }
        else
        {
            digitalWrite(LED_PIN, LOW);
        }
    }

    // Periodic stats for long-run reliability checks.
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
        Serial.print(timeoutFlushes);
        Serial.print(" disconnects=");
        Serial.println(disconnects);
    }
}