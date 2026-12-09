from flask import Flask, request, jsonify
import speech_recognition as sr
import io
import wave
import traceback

app = Flask(__name__)

@app.route('/transcribe', methods=['POST'])
def transcribe_audio():
    try:
        # DEBUG: Print what we're receiving
        print(f"DEBUG: Content-Length = {request.headers.get('Content-Length')}")
        print(f"DEBUG: Audio data size = {len(request.data)} bytes")
        print(f"DEBUG: Headers = {dict(request.headers)}")
        
        if not request.data:
            print("ERROR: No audio data in request body!")
            return jsonify({"error": "No audio data received"}), 400

        # Get raw audio data and metadata
        audio_data = request.data
        sample_rate = int(request.headers.get('X-Sample-Rate', 16000))
        bits_per_sample = int(request.headers.get('X-Bits-Per-Sample', 16))

        # Debug: Save raw audio to WAV file
        wav_buffer = io.BytesIO()
        try:
            with wave.open(wav_buffer, 'wb') as wav_file:
                wav_file.setnchannels(1)  # Mono
                wav_file.setsampwidth(bits_per_sample // 8)
                wav_file.setframerate(sample_rate)
                wav_file.writeframes(audio_data)
        except Exception as e:
            # Handle invalid audio format
            return jsonify({"error": f"Failed to process audio: {str(e)}"}), 400

        with open("received_audio.wav", "wb") as f:
            f.write(wav_buffer.getvalue())
        print("Saved received audio to 'received_audio.wav' for debugging.")

        # Initialize recognizer
        recognizer = sr.Recognizer()
        
        try:
            # Use the saved file path, NOT the BytesIO buffer
            print("DEBUG: Attempting to read audio file...")
            with sr.AudioFile("received_audio.wav") as source:
                audio_for_recognition = recognizer.record(source)
            print("DEBUG: Audio loaded successfully")
        except Exception as e:
            print(f"ERROR in AudioFile: {str(e)}")
            print(f"ERROR type: {type(e).__name__}")
            import traceback
            traceback.print_exc()
            return jsonify({"error": f"Failed to read audio for recognition: {str(e)}"}), 400

        # Recognize speech
        try:
            print("DEBUG: Starting Google Speech Recognition...")
            text = recognizer.recognize_google(audio_for_recognition)
            print(f"Transcription: {text}")
            return jsonify({"text": text})
        except sr.UnknownValueError as e:
            print(f"ERROR: Could not understand audio - {str(e)}")
            return jsonify({"error": "Could not understand audio"}), 400
        except sr.RequestError as e:
            print(f"ERROR: API error - {str(e)}")
            return jsonify({"error": f"API error: {e}"}), 500

    except Exception as e:
        # Catch any other unexpected errors
        print("Unexpected error:", traceback.format_exc())
        return jsonify({"error": f"Server error: {str(e)}"}), 500

if __name__ == '__main__':
    # Threaded=True allows handling multiple requests safely
    app.run(host='0.0.0.0', port=5001, debug=True, threaded=True)
