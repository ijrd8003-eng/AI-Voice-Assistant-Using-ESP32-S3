# AI Voice Assistant Using ESP32-S3

An IoT-based voice assistant project using ESP32-S3, INMP441 microphone, GC9A01A TFT display, and Python Flask. It supports speech-to-text conversion and text-to-speech audio output through Wi-Fi connectivity.

## Features

- Voice recording using INMP441 microphone.
- Speech-to-text using Google Speech Recognition.
- Text-to-speech audio generation.
- Wireless audio transmission using Wi-Fi.
- Voice transcription displayed on a round TFT screen.
- I2S audio processing and microphone testing.

## Hardware Requirements

- ESP32-S3 / Seeed XIAO ESP32-S3
- INMP441 I2S Microphone
- GC9A01A Round TFT Display
- I2S DAC / Amplifier and Speaker
- Wi-Fi Network

## Software & Libraries

- Arduino IDE
- Python 3
- Flask
- SpeechRecognition
- ArduinoJson
- Adafruit GC9A01A
- ESP32 Audio Library

## Project Structure

```text
AI-Voice-Assistant-Using-ESP32-S3/
│
├── Server.py
├── display_micS3/
│   └── display_micS3.ino
├── espS3_gtts/
│   └── espS3_gtts.ino
├── mic_sttesps3/
│   └── mic_sttesps3.ino
└── README.md
```

## Working Principle

1. INMP441 captures voice input through the ESP32-S3.
2. ESP32-S3 processes I2S audio and converts it into 16-bit PCM.
3. Audio data is transmitted to the Python Flask server over Wi-Fi.
4. The server converts audio into WAV format.
5. Google Speech Recognition converts speech into text.
6. The transcription is returned to the ESP32-S3 and displayed on the TFT screen.

The separate TTS firmware generates spoken output using the ESP32 audio library.

## Python Server Setup

Install the required packages:

```bash
pip install flask SpeechRecognition
```

Run the Flask server:

```bash
python "Server.py"
```

Server address:

```text
http://YOUR_COMPUTER_IP:5001/transcribe
```

## ESP32 Configuration

Update your Wi-Fi credentials and server IP in the Arduino code:

```cpp
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";

const char* serverURL =
"http://YOUR_COMPUTER_IP:5001/transcribe";
```

Make sure the ESP32-S3 and computer are connected to the same accessible Wi-Fi network.

## Recording Commands

Open the Serial Monitor at **115200 baud**.

| Command | Function |
|---|---|
| `r` | Start recording |
| `s` | Stop recording |
| `t` | Test microphone |
| `d` | Debug I2S |
| `w` | Test server connection |

## Technologies Used

ESP32-S3 • Arduino IDE • C++ • Python • Flask • Wi-Fi • I2S • HTTP • JSON • Speech Recognition

## Future Improvements

- AI-powered conversational responses.
- Wake-word detection.
- Smart home automation.
- Noise reduction and improved audio processing.
- Integrated speech-to-text and text-to-speech interaction.

## Author

**AI Voice Assistant Using ESP32-S3**

An IoT and embedded systems project exploring voice interaction, audio processing, and speech recognition using ESP32-S3.

---

**Note:** Replace example Wi-Fi credentials and IP addresses with your own. Never upload private passwords to a public GitHub repository.
