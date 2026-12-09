#include <WiFi.h>
#include <Audio.h>

// I2S pins for Seeed XIAO ESP32-S3
#define I2S_DOUT 1   // D2  - Data Out
#define I2S_BCLK 2   // D3  - Bit Clock
#define I2S_LRC  4   // D4  - Left/Right Clock

Audio audio;

const char* ssid     = "Wifi Name";
const char* password = "Wifi Password";

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("Connecting to WiFi...");
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }

  Serial.println("\nConnected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  audio.setPinout(I2S_BCLK, I2S_LRC, I2S_DOUT);
  audio.setVolume(50);

  audio.connecttospeech("Hello From XIAO ESP32 S3!", "en");
}

void loop() {
  audio.loop();
}

void audio_info(const char *info) {
  Serial.println(info);
}
