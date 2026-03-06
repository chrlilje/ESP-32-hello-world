#include <Arduino.h>
#include "BluetoothSerial.h"

BluetoothSerial SerialBT;

// Name advertised by the echo server.
const char *SERVER_NAME = "ESP32_ECHO";

// Local Bluetooth name for this client node.
const char *CLIENT_NAME = "ESP32_TALK_CLIENT";

// Send rate parameter: messages per second.
const uint32_t FIRE_RATE_HZ = 1;

// How long to wait for echo response before declaring timeout.
const unsigned long RESPONSE_TIMEOUT_MS = 1500;

// Status print interval.
const unsigned long STATS_INTERVAL_MS = 5000;

uint32_t seq = 0;
uint32_t sentCount = 0;
uint32_t okCount = 0;
uint32_t timeoutCount = 0;
uint32_t reconnectCount = 0;

unsigned long nextSendMs = 0;
unsigned long lastStatsMs = 0;

unsigned long minRttMs = 0;
unsigned long maxRttMs = 0;
unsigned long sumRttMs = 0;

unsigned long fireIntervalMs()
{
    if (FIRE_RATE_HZ == 0)
    {
        return 1000;
    }

    unsigned long interval = 1000UL / FIRE_RATE_HZ;
    if (interval == 0)
    {
        interval = 1;
    }
    return interval;
}

void clearIncoming()
{
    while (SerialBT.available())
    {
        SerialBT.read();
    }
}

bool connectToServer()
{
    Serial.print("Connecting to ");
    Serial.println(SERVER_NAME);

    bool connected = SerialBT.connect(SERVER_NAME);
    if (connected)
    {
        Serial.println("Connected");
        reconnectCount++;
        clearIncoming();
        return true;
    }

    Serial.println("Connect failed");
    return false;
}

bool waitForLine(String &response, unsigned long timeoutMs)
{
    response = "";
    unsigned long startedMs = millis();

    while ((millis() - startedMs) < timeoutMs)
    {
        while (SerialBT.available())
        {
            char c = (char)SerialBT.read();

            if (c == '\r')
            {
                continue;
            }

            if (c == '\n')
            {
                return response.length() > 0;
            }

            response += c;

            if (response.length() > 300)
            {
                return true;
            }
        }

        delay(1);
    }

    return false;
}

void logStats()
{
    Serial.print("stats sent=");
    Serial.print(sentCount);
    Serial.print(" ok=");
    Serial.print(okCount);
    Serial.print(" timeout=");
    Serial.print(timeoutCount);
    Serial.print(" reconnects=");
    Serial.print(reconnectCount);

    if (okCount > 0)
    {
        unsigned long avg = sumRttMs / okCount;
        Serial.print(" rtt_ms(min/avg/max)=");
        Serial.print(minRttMs);
        Serial.print('/');
        Serial.print(avg);
        Serial.print('/');
        Serial.print(maxRttMs);
    }

    Serial.println();
}

void setup()
{
    Serial.begin(115200);

    if (!SerialBT.begin(CLIENT_NAME, true))
    {
        Serial.println("Bluetooth init failed");
        while (true)
        {
            delay(1000);
        }
    }

    Serial.println("BT client ready");
    Serial.print("Fire rate (Hz): ");
    Serial.println(FIRE_RATE_HZ);

    connectToServer();

    nextSendMs = millis() + fireIntervalMs();
    lastStatsMs = millis();
}

void loop()
{
    if (!SerialBT.connected(10))
    {
        connectToServer();
        delay(500);
        return;
    }

    unsigned long now = millis();

    if (now >= nextSendMs)
    {
        seq++;
        String payload = "seq=" + String(seq) + ",ts=" + String(now);

        clearIncoming();

        unsigned long sendStart = millis();
        SerialBT.println(payload);
        sentCount++;

        String response;
        bool gotResponse = waitForLine(response, RESPONSE_TIMEOUT_MS);

        if (gotResponse)
        {
            unsigned long rttMs = millis() - sendStart;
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

            Serial.print("tx: ");
            Serial.print(payload);
            Serial.print(" | rx: ");
            Serial.print(response);
            Serial.print(" | rtt_ms=");
            Serial.println(rttMs);
        }
        else
        {
            timeoutCount++;
            Serial.print("tx: ");
            Serial.print(payload);
            Serial.println(" | timeout waiting echo");
        }

        nextSendMs = now + fireIntervalMs();
    }

    if ((now - lastStatsMs) >= STATS_INTERVAL_MS)
    {
        lastStatsMs = now;
        logStats();
    }
}
