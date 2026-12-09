#include <WiFi.h>
#include <HTTPClient.h>
#include <driver/i2s.h>
#include <Adafruit_GC9A01A.h>
#include <SPI.h>
#include <ArduinoJson.h>
#include <math.h>

// ================= DISPLAY =================
#define TFT_CS   4
#define TFT_DC   3
#define TFT_RST  -1

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);

// ================= WIFI =================
const char* ssid = "Wifi Name";
const char* password = "Wifi Password";

// ================= SERVER =================
const char* serverURL = "http://192.168.40.252:5001/transcribe";

// ================= MIC =================
#define I2S_WS   7
#define I2S_SD   44
#define I2S_SCK  8

#define SAMPLE_RATE         16000
#define I2S_BUFFER_SIZE     1024
#define RECORD_DURATION_MS  3000

#define TOTAL_SAMPLES (SAMPLE_RATE * RECORD_DURATION_MS / 1000)
#define AUDIO_BUFFER_SIZE (TOTAL_SAMPLES * 2)

uint8_t* audio_buffer;
size_t audio_buffer_pos = 0;

bool is_recording = false;
unsigned long recording_start_time = 0;

// ================= UI STATE =================
enum UIState
{
  UI_IDLE,
  UI_LISTENING,
  UI_PROCESSING,
  UI_RESULT
};

UIState currentUI = UI_IDLE;

// =====================================================
// SETUP
// =====================================================

void setup()
{
  Serial.begin(115200);

  // DISPLAY INIT
  SPI.begin(6, -1, 5, 4);

  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(GC9A01A_BLACK);

  tft.setTextColor(GC9A01A_WHITE);
  tft.setTextSize(2);
  tft.setCursor(20, 110);
  tft.print("Connecting WiFi");

  // WIFI CONNECT
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  tft.fillScreen(GC9A01A_BLACK);
  tft.setCursor(60, 110);
  tft.print("WiFi OK");

  // I2S CONFIG
  i2s_config_t i2s_config =
  {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };

  i2s_pin_config_t pin_config =
  {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };

  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pin_config);

  i2s_set_clk(
    I2S_NUM_0,
    SAMPLE_RATE,
    I2S_BITS_PER_SAMPLE_32BIT,
    I2S_CHANNEL_MONO
  );

  audio_buffer = (uint8_t*)malloc(AUDIO_BUFFER_SIZE);

  delay(1000);

  showMessage("Ready Press r");
}

// =====================================================
// LOOP
// =====================================================

void loop()
{
  // SERIAL COMMAND
  if (Serial.available())
  {
    char c = Serial.read();

    if (c == 'r')
    {
      startRecording();
      currentUI = UI_LISTENING;
    }
  }

  // RECORDING
  if (is_recording)
  {
    captureAudio();

    if (millis() - recording_start_time > RECORD_DURATION_MS)
    {
      is_recording = false;

      currentUI = UI_PROCESSING;

      showProcessing();

      stopRecordingAndSend();

      currentUI = UI_RESULT;
    }

    return;
  }

  // UI UPDATE
  switch (currentUI)
  {
    case UI_LISTENING:
      updateListeningUI();
      break;

    case UI_PROCESSING:
      updateProcessingWave();
      break;

    default:
      break;
  }

  delay(30);
}

// =====================================================
// RECORD START
// =====================================================

void startRecording()
{
  audio_buffer_pos = 0;

  is_recording = true;

  recording_start_time = millis();

  Serial.println("Recording...");
}

// =====================================================
// AUDIO CAPTURE
// =====================================================

void captureAudio()
{
  int32_t raw[256];

  size_t bytes_read;

  i2s_read(
    I2S_NUM_0,
    raw,
    sizeof(raw),
    &bytes_read,
    portMAX_DELAY
  );

  int samples = bytes_read / 4;

  for (int i = 0; i < samples; i++)
  {
    int32_t sample = raw[i] >> 8;

    int16_t s16 = sample >> 8;

    if (audio_buffer_pos + 2 < AUDIO_BUFFER_SIZE)
    {
      audio_buffer[audio_buffer_pos++] = s16 & 0xFF;
      audio_buffer[audio_buffer_pos++] = (s16 >> 8) & 0xFF;
    }
  }
}

// =====================================================
// SEND AUDIO
// =====================================================

void stopRecordingAndSend()
{
  HTTPClient http;

  http.begin(serverURL);

  http.addHeader("Content-Type", "application/octet-stream");
  http.addHeader("X-Sample-Rate", "16000");
  http.addHeader("X-Bits-Per-Sample", "16");
  http.addHeader("X-Num-Channels", "1");

  int code = http.POST(audio_buffer, audio_buffer_pos);

  if (code > 0)
  {
    String response = http.getString();

    Serial.println(response);

    DynamicJsonDocument doc(512);

    DeserializationError err =
      deserializeJson(doc, response);

    if (!err)
    {
      const char* text = doc["text"];

      if (text)
      {
        showMessage(String(text));
      }
      else
      {
        showMessage("No text");
      }
    }
    else
    {
      showMessage("Parse Error");
    }
  }
  else
  {
    showMessage("HTTP Error");
  }

  http.end();
}

// =====================================================
// PROCESSING UI
// =====================================================

void showProcessing()
{
  tft.fillScreen(GC9A01A_BLACK);

  tft.setTextColor(GC9A01A_WHITE);
  tft.setTextSize(2);

  String msg = "Processing...";

  int16_t x1, y1;
  uint16_t w, h;

  tft.getTextBounds(msg, 0, 0, &x1, &y1, &w, &h);

  tft.setCursor((240 - w) / 2, 120);

  tft.print(msg);
}

// =====================================================
// LISTENING UI
// =====================================================

void updateListeningUI()
{
  static int radius = 20;
  static int dir = 1;

  tft.fillScreen(GC9A01A_BLACK);

  tft.drawCircle(120, 120, 100, GC9A01A_BLUE);

  tft.setTextColor(GC9A01A_GREEN);
  tft.setTextSize(2);

  tft.setCursor(60, 110);
  tft.print("Listening");

  tft.drawCircle(120, 120, radius, GC9A01A_GREEN);

  radius += dir * 2;

  if (radius > 60 || radius < 20)
  {
    dir *= -1;
  }
}

// =====================================================
// PROCESSING WAVE
// =====================================================

void updateProcessingWave()
{
  static int shift = 0;

  tft.fillScreen(GC9A01A_BLACK);

  for (int i = 0; i < 20; i++)
  {
    int x = 20 + i * 10;

    int h = 20 + 10 * sin((i + shift) * 0.5);

    tft.drawFastVLine(
      x,
      120 - h / 2,
      h,
      GC9A01A_BLUE
    );
  }

  shift++;
}

// =====================================================
// MESSAGE DISPLAY
// =====================================================

void showMessage(String text)
{
  tft.fillScreen(GC9A01A_BLACK);

  tft.setTextColor(GC9A01A_WHITE);
  tft.setTextSize(2);

  int16_t x1, y1;
  uint16_t w, h;

  tft.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);

  int x = (240 - w) / 2;

  tft.setCursor(x, 120);

  tft.print(text);
}
