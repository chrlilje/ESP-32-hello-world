#include <Arduino.h>
#include "BluetoothSerial.h"

BluetoothSerial SerialBT;

// Name advertised by the echo server.
const char *SERVER_NAME = "ESP32_ECHO";

// Local Bluetooth name for this client node.
const char *CLIENT_NAME = "ESP32_TALK_CLIENT";

// Number of consecutive send/echo checks per burst.
const uint32_t TESTS_PER_BURST = 100;

// Delay between bursts (ms). Keep small for repeated testing.
const unsigned long BURST_PAUSE_MS = 1000;

// How long to wait for echo response before declaring timeout.
const unsigned long RESPONSE_TIMEOUT_MS = 1500;

uint32_t seq = 0;
uint32_t reconnectCount = 0;

unsigned long nextBurstMs = 0;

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

void runBurstTest()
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

        clearIncoming();

        unsigned long sendStartMs = millis();
        SerialBT.println(payload);
        sentCount++;

        String response;
        bool gotResponse = waitForLine(response, RESPONSE_TIMEOUT_MS);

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
    Serial.print(" reconnects=");
    Serial.print(reconnectCount);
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
    Serial.print("Tests per burst: ");
    Serial.println(TESTS_PER_BURST);

    connectToServer();

    nextBurstMs = millis();
}

void loop()
{
    if (!SerialBT.connected(10))
    {
        connectToServer();
        delay(500);
        return;
    }

    if (millis() >= nextBurstMs)
    {
        runBurstTest();
        nextBurstMs = millis() + BURST_PAUSE_MS;
    }
}
