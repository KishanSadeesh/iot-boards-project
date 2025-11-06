from flask import Flask, jsonify
from firebase_admin import credentials, initialize_app, db
import threading, time, requests, random

# ====== CONFIGURATION ======
cred = credentials.Certificate("firebase_service_account.json")  # Firebase Admin key file
initialize_app(cred, {
    "databaseURL": "https://wearable-sub-project-default-rtdb.firebaseio.com/"
})

# OpenRouter API key & model
OPENROUTER_API_KEY = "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"
OPENROUTER_MODEL = "anthropic/claude-3.5-sonnet"  # stable, supported model

# ===== Optional SMS Alert (Uncomment if needed) =====
# from twilio.rest import Client
# client = Client("ACCOUNT_SID", "AUTH_TOKEN")
# EMERGENCY_PHONE = "+91XXXXXXXXXX"

app = Flask(__name__)

# ====== LOCAL AI FALLBACK ======
def local_ai_message(context):
    """Fallback message if AI API fails."""
    templates = [
        "Stay calm. Help is on the way.",
        "Take deep breaths and stay relaxed.",
        "You're doing fine, stay composed.",
        "Move to a safe place and remain still.",
        "Keep calm and wait for help."
    ]
    if "fall" in context.lower():
        return "Fall detected! Stay calm and wait for help."
    elif "air" in context.lower():
        return "Air quality unsafe! Move to a ventilated area."
    elif "heart" in context.lower():
        return "Heart rate irregular, rest and hydrate."
    return random.choice(templates)

# ====== AI Wellness Message via OpenRouter ======
def generate_ai_message(context):
    """Generate short wellness message using OpenRouter AI."""
    if not OPENROUTER_API_KEY:
        print("⚠️ No OpenRouter API key, using local fallback.")
        return local_ai_message(context)

    try:
        headers = {
            "Authorization": f"Bearer {OPENROUTER_API_KEY}",
            "Content-Type": "application/json",
            "HTTP-Referer": "http://localhost:5000",  # required header for OpenRouter
            "X-Title": "Wearable Health AI"
        }
        prompt = f"""
        You are a health and environment alert assistant for a wearable safety device.

        Summarize the following data in **one short alert message (max 1-2 sentences)** 
        that includes both health and air-quality risk. Be calm but clear.
        Write a concise human-readable alert suitable for a smartwatch display. 
        Example style:
            - "Fall detected! Heart rate high, move to fresh air — CO levels elevated."
            - "Normal vitals and clean air — all safe."
            - "Air quality poor, stay indoors and rest for a moment."
        {context}
        Keep it short, direct, and context-aware.
        """

        payload = {
            "model": OPENROUTER_MODEL,
            "messages": [
                {
                    "role": "user",
                    "content": prompt,
                }
            ],
            "max_tokens": 60
        }

        response = requests.post(
            "https://openrouter.ai/api/v1/chat/completions",
            headers=headers,
            json=payload,
            timeout=20
        )

        data = response.json()
        if "choices" in data and len(data["choices"]) > 0:
            msg = data["choices"][0]["message"]["content"].strip()
            print("🧠 AI Message:", msg)
            return msg
        else:
            print("⚠️ Unexpected AI response:", data)
            return local_ai_message(context)

    except Exception as e:
        print("AI Error:", e)
        return local_ai_message(context)

# ====== Firebase Monitoring Thread ======
def monitor_firebase():
    ref_air = db.reference("devices/aq-01/air")
    ref_vitals = db.reference("devices/wearable-01/vitals")

    last_aqi = None
    last_fall_time = 0
    last_hr_alert = 0

    while True:
        try:
            air_data = ref_air.get() or {}
            vitals = ref_vitals.get() or {}

            aqi = air_data.get("aqi", 0)
            severity = air_data.get("severity", "LOW")
            activity = vitals.get("activity", "").lower()
            heart_rate = vitals.get("heart_rate", 0)

            # ----- Air Quality Alert -----
            if severity == "HIGH" and aqi != last_aqi:
                print(f"⚠️ Air Hazard Detected! AQI={aqi}")
                ai_msg = generate_ai_message(f"Air quality is hazardous (AQI {aqi}).")
                try:
                    db.reference("devices/wearable-01/vitals/ai_message").set(ai_msg)
                    print("✅ AI message written to Firebase.")
                except Exception as e:
                    print("❌ Firebase write error:", e)
                last_aqi = aqi

            # ----- Fall Detection Alert (with cooldown) -----
            if activity == "fall" and time.time() - last_fall_time > 30:
                print("🚨 Fall Detected!")
                ai_msg = generate_ai_message("Fall detected! Provide reassurance and safety instructions.")
                try:
                    db.reference("devices/wearable-01/vitals/ai_message").set(ai_msg)
                    print("✅ AI message written to Firebase.")
                except Exception as e:
                    print("❌ Firebase write error:", e)
                last_fall_time = time.time()

            # ----- Heart Rate Alerts (with 20s cooldown) -----
            if heart_rate > 120 and time.time() - last_hr_alert > 20:
                print(f"❤️ High Heart Rate Detected: {heart_rate}")
                ai_msg = generate_ai_message(f"Heart rate is {heart_rate}, which is high.")
                db.reference("devices/wearable-01/vitals/ai_message").set(ai_msg)
                print("❤️ High HR message written to Firebase.")
                last_hr_alert = time.time()

            if 0 < heart_rate < 55 and time.time() - last_hr_alert > 20:
                print(f"💤 Low Heart Rate Detected: {heart_rate}")
                ai_msg = generate_ai_message(f"Heart rate is {heart_rate}, which is low.")
                db.reference("devices/wearable-01/vitals/ai_message").set(ai_msg)
                print("💤 Low HR message written to Firebase.")
                last_hr_alert = time.time()

            time.sleep(5)

        except Exception as e:
            print("Firebase Monitor Error:", e)
            time.sleep(5)

# ====== Flask Routes ======
@app.route("/")
def index():
    return jsonify({
        "status": "Flask server running ✅",
        "firebase": "connected",
        "ai_model": OPENROUTER_MODEL
    })

# Start Firebase monitor thread
threading.Thread(target=monitor_firebase, daemon=True).start()

# ====== Run Flask App ======
if __name__ == "__main__":
    app.run(host="0.0.0.0", port=5000)
