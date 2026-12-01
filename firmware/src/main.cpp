#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

#define LED_PIN 48
#define LED_COUNT 1
#define BRIGHTNESS 30 // 0-255

Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

int loopCount = 0;
const uint32_t loopDelay = 500;

void setup()
{
  Serial.begin(115200);
  Serial.println("OpenP1Bridge booted!");

  strip.begin();
  strip.setBrightness(BRIGHTNESS);
  strip.show();
}

void loop()
{
  uint8_t stap = loopCount;
  uint32_t kleur;

  if (stap < 4)
  {
    kleur = strip.Color(255, 0, 0);
  }
  else if (stap < 8)
  {
    kleur = strip.Color(0, 255, 0);
  }
  else
  {
    kleur = strip.Color(255, 100, 0);
  }

  strip.setPixelColor(0, kleur);
  strip.show();

  Serial.println("OpenP1Bridge booted! " + String(loopCount));
  loopCount++;
  if (loopCount > 9)
    loopCount = 0;

  delay(loopDelay);
}