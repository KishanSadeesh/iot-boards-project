import streamlit as st
import firebase_admin
from firebase_admin import credentials, db
import time

# --- Firebase Initialization (safe for Streamlit reruns) ---
if not firebase_admin._apps:          # only run once
    cred = credentials.Certificate("firebase_service_account.json")
    firebase_admin.initialize_app(cred, {
        "databaseURL": "https://wearable-sub-project-default-rtdb.firebaseio.com/"
    })
else:
    # use the already-created default app
    firebase_admin.get_app()

# ===== Page Setup =====
st.set_page_config(page_title="Wearable Health + Air Monitor", layout="wide")
st.title("🌿 Real-Time Health & Air Quality Dashboard")
st.markdown("---")

# ===== Layout =====
col1, col2 = st.columns(2)

# ===== Function to Fetch Firebase Data =====
def get_data(path):
    try:
        ref = db.reference(path)
        data = ref.get()
        return data if data else {}
    except Exception as e:
        st.error(f"Error reading from Firebase: {e}")
        return {}

# ===== Main Dashboard Loop =====
refresh_rate = 5  # seconds
placeholder = st.empty()

while True:
    with placeholder.container():
        vitals = get_data("devices/wearable-01/vitals")
        air = get_data("devices/aq-01/air")

        with col1:
            st.subheader("🩺 Wearable Vitals")
            st.metric("Heart Rate (bpm)", vitals.get("heart_rate", "—"))
            st.write("**Activity:**", vitals.get("activity", "N/A"))
            st.info(vitals.get("ai_message", "Waiting for data..."))

        with col2:
            st.subheader("🌫️ Air Quality Data")
            st.metric("Air Quality Index (AQI)", air.get("aqi", "—"))
            st.metric("CO (ppm)", air.get("co_ppm", "—"))
            st.metric("Smoke Index", air.get("smoke_idx", "—"))
            st.metric("Severity", air.get("severity", "—"))

            # Alert box
            if air.get("toxic_alert", False):
                st.error("🚨 **TOXIC AIR DETECTED!** Move to a ventilated area immediately.")
            elif vitals.get("activity", "").lower() == "fall":
                st.warning("⚠️ **Fall Detected!** Check on the user immediately.")
            else:
                st.success("✅ Environment and vitals are normal.")

        st.caption(f"Last update: {time.strftime('%H:%M:%S')} | Auto-refresh every {refresh_rate}s")
        st.markdown("---")

    time.sleep(refresh_rate)
