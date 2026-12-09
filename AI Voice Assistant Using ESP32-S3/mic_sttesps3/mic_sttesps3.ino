#include <WiFi.h>
#include <HTTPClient.h>
#include <driver/i2s.h>
#include <algorithm>  // Add this for min/max functions

// WiFi credentials
const char* ssid = "Store";
const char* password = "01234567890";

// Server details
const char* serverURL = "http://192.168.80.252:5000/transcribe";

// I2S pins for INMP441
#define I2S_WS 7   // D8 - LRCLK
#define I2S_SD 44  // D7 - Data
#define I2S_SCK 8  // D9 - BCLK

// I2S configuration
#define SAMPLE_RATE 16000
#define I2S_BUFFER_SIZE 1024
#define NUM_CHANNELS 1

// INMP441 specific configuration
#define BITS_PER_SAMPLE 32  // INMP441 outputs 32-bit data

// Audio recording configuration
#define RECORD_DURATION_MS 3000  // Record for 3 seconds
#define TOTAL_SAMPLES (SAMPLE_RATE * RECORD_DURATION_MS / 1000)
// We'll store as 16-bit for server compatibility
#define AUDIO_BUFFER_SIZE (TOTAL_SAMPLES * 2)  // 2 bytes per sample for 16-bit

uint8_t* audio_buffer;  // Will store 16-bit PCM data
size_t audio_buffer_pos = 0;
bool is_recording = false;
unsigned long recording_start_time = 0;
int total_samples_collected = 0;

// Helper function for min
template<typename T>
T my_min(T a, T b) {
  return (a < b) ? a : b;
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n=== ESP32-S3 INMP441 Audio Recorder ===");
  
  // Connect to WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to WiFi");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
  
  // Initialize I2S with proper INMP441 settings
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,  // I2S Philips standard
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = I2S_BUFFER_SIZE,
    .use_apll = true,  // Use Audio PLL for accurate clock
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };
  
  i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };
  
  esp_err_t err = i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  if (err != ESP_OK) {
    Serial.print("I2S driver install failed: ");
    Serial.println(err);
    while(1);
  }
  
  err = i2s_set_pin(I2S_NUM_0, &pin_config);
  if (err != ESP_OK) {
    Serial.print("I2S set pin failed: ");
    Serial.println(err);
    while(1);
  }
  
  // Set clock - VERY IMPORTANT for INMP441
  err = i2s_set_clk(I2S_NUM_0, SAMPLE_RATE, I2S_BITS_PER_SAMPLE_32BIT, I2S_CHANNEL_MONO);
  if (err != ESP_OK) {
    Serial.print("I2S set clock failed: ");
    Serial.println(err);
  }
  
  // Allocate audio buffer for 16-bit PCM
  Serial.print("Allocating ");
  Serial.print(AUDIO_BUFFER_SIZE);
  Serial.println(" bytes for 16-bit audio buffer...");
  
  audio_buffer = (uint8_t*)malloc(AUDIO_BUFFER_SIZE);
  if (!audio_buffer) {
    Serial.println("Failed to allocate audio buffer!");
    while(1);
  }
  
  Serial.println("\nSystem initialized successfully!");
  Serial.println("Commands via Serial Monitor:");
  Serial.println("  'r' - Start recording (3 seconds)");
  Serial.println("  's' - Stop recording immediately");
  Serial.println("  't' - Test microphone");
  Serial.println("  'd' - Debug I2S configuration");
  Serial.println("  'w' - Test WiFi connection to server");
}

void loop() {
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    Serial.print("Command: ");
    Serial.println(cmd);
    
    switch(cmd) {
      case 'r':
        if (!is_recording) {
          startRecording();
        }
        break;
      case 's':
        if (is_recording) {
          stopRecordingAndSend();
        }
        break;
      case 't':
        testMicrophone();
        break;
      case 'd':
        debugI2S();
        break;
      case 'w':
        testWiFiToServer();
        break;
    }
  }
  
  if (is_recording) {
    captureAudio();
    
    if (millis() - recording_start_time >= RECORD_DURATION_MS) {
      stopRecordingAndSend();
    }
  }
  
  delay(10);
}

void startRecording() {
  audio_buffer_pos = 0;
  total_samples_collected = 0;
  is_recording = true;
  recording_start_time = millis();
  
  Serial.println("\n=== START RECORDING ===");
  Serial.println("Speak clearly into the microphone...");
  Serial.print("Target: ");
  Serial.print(RECORD_DURATION_MS / 1000.0, 1);
  Serial.println(" seconds of audio");
}

void captureAudio() {
  // Read raw 32-bit I2S data
  int32_t raw_buffer[I2S_BUFFER_SIZE / 4];
  size_t bytes_read;
  
  esp_err_t result = i2s_read(I2S_NUM_0, raw_buffer, I2S_BUFFER_SIZE, &bytes_read, portMAX_DELAY);
  
  if (result == ESP_OK && bytes_read > 0) {
    int samples_read = bytes_read / 4;
    
    // Convert 32-bit I2S to 16-bit PCM
    // INMP441: Data is 24-bit left-justified in 32-bit frame
    // We need to extract the meaningful 24 bits and convert to 16 bits
    
    for (int i = 0; i < samples_read; i++) {
      // Extract 24-bit sample (shift right by 8 to remove padding)
      int32_t sample_24bit = raw_buffer[i] >> 8;
      
      // Convert 24-bit to 16-bit (scale down)
      // For 24-bit signed: range is -8388608 to 8388607
      // For 16-bit signed: range is -32768 to 32767
      int16_t sample_16bit;
      
      // Simple shift (preserves sign)
      sample_16bit = (int16_t)(sample_24bit >> 8);
      
      // Store in buffer (little endian)
      if (audio_buffer_pos + 2 <= AUDIO_BUFFER_SIZE) {
        audio_buffer[audio_buffer_pos++] = sample_16bit & 0xFF;
        audio_buffer[audio_buffer_pos++] = (sample_16bit >> 8) & 0xFF;
        total_samples_collected++;
      }
    }
    
    // Show progress
    static unsigned long last_progress = 0;
    if (millis() - last_progress >= 500) {
      last_progress = millis();
      float progress = (millis() - recording_start_time) * 100.0 / RECORD_DURATION_MS;
      Serial.print("Recording: ");
      Serial.print(progress, 0);
      Serial.print("% (");
      Serial.print(total_samples_collected);
      Serial.print("/");
      Serial.print(TOTAL_SAMPLES);
      Serial.println(" samples)");
    }
  }
}

void stopRecordingAndSend() {
  if (!is_recording) return;
  
  is_recording = false;
  unsigned long actual_duration = millis() - recording_start_time;
  
  Serial.println("\n=== RECORDING STOPPED ===");
  Serial.print("Duration: ");
  Serial.print(actual_duration / 1000.0, 2);
  Serial.println(" seconds");
  Serial.print("Samples collected: ");
  Serial.print(total_samples_collected);
  Serial.print(" (");
  Serial.print(audio_buffer_pos);
  Serial.println(" bytes)");
  
  // Analyze the captured audio
  analyzeAudio(audio_buffer, audio_buffer_pos);
  
  if (total_samples_collected > SAMPLE_RATE * 1) {  // At least 1 second
    sendAudioToServer(audio_buffer, audio_buffer_pos);
  } else {
    Serial.println("ERROR: Not enough audio data collected!");
  }
  
  Serial.println("\nReady for next command...");
}

void analyzeAudio(uint8_t* data, size_t length) {
  if (length < 4) {
    Serial.println("Not enough data for analysis");
    return;
  }
  
  int16_t* samples = (int16_t*)data;
  int sample_count = length / 2;
  
  int16_t min_val = 32767;
  int16_t max_val = -32768;
  int32_t sum = 0;
  int silent_samples = 0;
  
  for (int i = 0; i < sample_count; i++) {
    int16_t val = samples[i];
    if (val < min_val) min_val = val;
    if (val > max_val) max_val = val;
    sum += abs(val);
    
    if (abs(val) < 100) {  // Threshold for silence
      silent_samples++;
    }
  }
  
  int16_t avg_amplitude = sum / sample_count;
  float silent_percent = (silent_samples * 100.0) / sample_count;
  
  Serial.println("Audio Analysis:");
  Serial.print("  Samples: ");
  Serial.println(sample_count);
  Serial.print("  Min: ");
  Serial.println(min_val);
  Serial.print("  Max: ");
  Serial.println(max_val);
  Serial.print("  Avg amplitude: ");
  Serial.println(avg_amplitude);
  Serial.print("  Dynamic range: ");
  Serial.println(max_val - min_val);
  Serial.print("  Silence (<100): ");
  Serial.print(silent_percent, 1);
  Serial.println("%");
  
  if (silent_percent > 90) {
    Serial.println("  WARNING: Audio is mostly silent!");
  } else if (avg_amplitude < 100) {
    Serial.println("  WARNING: Very low average amplitude!");
  } else if (avg_amplitude > 1000) {
    Serial.println("  GOOD: Strong signal detected");
  }
}

void sendAudioToServer(uint8_t* audio_data, size_t data_length) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("ERROR: WiFi not connected!");
    WiFi.reconnect();
    return;
  }
  
  HTTPClient http;
  
  Serial.println("\nSending to server...");
  Serial.print("Size: ");
  Serial.print(data_length);
  Serial.print(" bytes (");
  Serial.print(data_length / 1024.0, 1);
  Serial.println(" KB)");
  Serial.print("Duration: ");
  Serial.print(data_length / (2.0 * SAMPLE_RATE), 2);
  Serial.println(" seconds");
  
  http.begin(serverURL);
  http.addHeader("Content-Type", "application/octet-stream");
  http.addHeader("X-Sample-Rate", String(SAMPLE_RATE));
  http.addHeader("X-Bits-Per-Sample", "16");  // We're sending 16-bit now
  http.addHeader("X-Num-Channels", String(NUM_CHANNELS));
  
  Serial.println("Uploading...");
  
  int start_time = millis();
  int httpResponseCode = http.POST(audio_data, data_length);
  int upload_time = millis() - start_time;
  
  Serial.print("Upload time: ");
  Serial.print(upload_time);
  Serial.println(" ms");
  
  Serial.print("HTTP Response: ");
  Serial.println(httpResponseCode);
  
  if (httpResponseCode > 0) {
    String response = http.getString();
    Serial.println("Server Response:");
    Serial.println(response);
    
    // Simple JSON parsing
    if (response.indexOf("\"text\":") > 0) {
      Serial.println("\n✓ Transcription found!");
    }
  } else {
    Serial.print("ERROR: HTTP ");
    Serial.println(httpResponseCode);
    Serial.print("Error: ");
    Serial.println(http.errorToString(httpResponseCode));
  }
  
  http.end();
  Serial.println("=== Transfer complete ===\n");
}

void testMicrophone() {
  Serial.println("\n=== MICROPHONE TEST ===");
  Serial.println("Recording 1 second...");
  
  const int test_ms = 1000;
  const int test_samples = SAMPLE_RATE * test_ms / 1000;
  const int test_buffer_size = test_samples * 2;
  
  uint8_t* test_buffer = (uint8_t*)malloc(test_buffer_size);
  if (!test_buffer) {
    Serial.println("Failed to allocate test buffer");
    return;
  }
  
  size_t test_pos = 0;
  unsigned long test_start = millis();
  
  while (millis() - test_start < test_ms) {
    int32_t raw_buffer[I2S_BUFFER_SIZE / 4];
    size_t bytes_read;
    
    i2s_read(I2S_NUM_0, raw_buffer, I2S_BUFFER_SIZE, &bytes_read, portMAX_DELAY);
    
    if (bytes_read > 0) {
      int samples_read = bytes_read / 4;
      for (int i = 0; i < samples_read && test_pos + 2 <= test_buffer_size; i++) {
        // Convert 32-bit I2S to 16-bit PCM
        int32_t sample_24bit = raw_buffer[i] >> 8;
        int16_t sample_16bit = (int16_t)(sample_24bit >> 8);
        
        test_buffer[test_pos++] = sample_16bit & 0xFF;
        test_buffer[test_pos++] = (sample_16bit >> 8) & 0xFF;
      }
    }
  }
  
  Serial.print("Test complete: ");
  Serial.print(test_pos);
  Serial.println(" bytes");
  
  analyzeAudio(test_buffer, test_pos);
  
  // Save a small sample for debugging
  Serial.println("First 10 samples (16-bit):");
  int16_t* samples = (int16_t*)test_buffer;
  int print_count = (test_pos/2 < 10) ? test_pos/2 : 10;  // Fixed: use explicit comparison
  for (int i = 0; i < print_count; i++) {
    Serial.print("  [");
    Serial.print(i);
    Serial.print("]: ");
    Serial.println(samples[i]);
  }
  
  free(test_buffer);
  Serial.println("=== END TEST ===\n");
}

void debugI2S() {
  Serial.println("\n=== I2S DEBUG INFO ===");
  
  i2s_driver_uninstall(I2S_NUM_0);
  delay(100);
  
  // Test different I2S configurations
  Serial.println("Testing I2S configurations...");
  
  // Try different communication formats
  i2s_comm_format_t formats[] = {
    I2S_COMM_FORMAT_STAND_I2S,
    I2S_COMM_FORMAT_STAND_MSB,
    I2S_COMM_FORMAT_STAND_PCM_SHORT,
    I2S_COMM_FORMAT_STAND_PCM_LONG,
  };
  
  const char* format_names[] = {
    "I2S Philips",
    "MSB",
    "PCM Short",
    "PCM Long"
  };
  
  for (int i = 0; i < 4; i++) {
    Serial.print("\nTesting format: ");
    Serial.println(format_names[i]);
    
    i2s_config_t test_config = {
      .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
      .sample_rate = 16000,
      .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
      .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
      .communication_format = formats[i],
      .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
      .dma_buf_count = 4,
      .dma_buf_len = 256,
      .use_apll = true,
      .tx_desc_auto_clear = false,
      .fixed_mclk = 0
    };
    
    if (i2s_driver_install(I2S_NUM_0, &test_config, 0, NULL) == ESP_OK) {
      i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_SCK,
        .ws_io_num = I2S_WS,
        .data_out_num = I2S_PIN_NO_CHANGE,
        .data_in_num = I2S_SD
      };
      i2s_set_pin(I2S_NUM_0, &pin_config);
      
      // Read a few samples
      int32_t buffer[8];
      size_t bytes_read;
      i2s_read(I2S_NUM_0, buffer, 32, &bytes_read, 100);
      
      Serial.print("  Read ");
      Serial.print(bytes_read);
      Serial.println(" bytes");
      
      if (bytes_read > 0) {
        Serial.print("  Samples: ");
        for (int j = 0; j < bytes_read/4; j++) {
          Serial.print(buffer[j]);
          Serial.print(" ");
        }
        Serial.println();
      }
      
      i2s_driver_uninstall(I2S_NUM_0);
      delay(50);
    }
  }
  
  // Reinstall original configuration
  setupI2S();
  Serial.println("\n=== END DEBUG ===\n");
}

void setupI2S() {
  i2s_config_t i2s_config = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = I2S_BUFFER_SIZE,
    .use_apll = true,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };
  
  i2s_pin_config_t pin_config = {
    .bck_io_num = I2S_SCK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_SD
  };
  
  i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_NUM_0, &pin_config);
  i2s_set_clk(I2S_NUM_0, SAMPLE_RATE, I2S_BITS_PER_SAMPLE_32BIT, I2S_CHANNEL_MONO);
}

void testWiFiToServer() {
  Serial.println("\n=== SERVER CONNECTION TEST ===");
  
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi not connected!");
    return;
  }
  
  HTTPClient http;
  String testURL = String(serverURL).substring(0, String(serverURL).lastIndexOf('/')) + "/health";
  
  Serial.print("Testing connection to: ");
  Serial.println(testURL);
  
  http.begin(testURL);
  int httpCode = http.GET();
  
  Serial.print("HTTP Response: ");
  Serial.println(httpCode);
  
  if (httpCode > 0) {
    String response = http.getString();
    Serial.print("Response: ");
    Serial.println(response);
    Serial.println("✓ Server is reachable!");
  } else {
    Serial.print("ERROR: ");
    Serial.println(http.errorToString(httpCode));
  }
  
  http.end();
  Serial.println("=== END TEST ===\n");
}