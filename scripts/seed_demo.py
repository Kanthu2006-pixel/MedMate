#!/usr/bin/env python3
"""
MedMate Repeatable Demonstration Data Seeder (API-driven)

Seeds a dedicated demonstration account via the real MedMate C REST API
so every record goes through normal validation, password hashing, user
isolation, C DSA synchronization, and SQLite persistence.

Usage:
    python scripts/seed_demo.py            # Seed demo account & records (idempotent)
    python scripts/seed_demo.py --cleanup  # Remove ONLY demo records created by this script

Environment / Flags:
    --api-url   Base URL of running MedMate server (default: http://127.0.0.1:8080)
    --email     Demo account email (default: demo@medmate.local)
    --name      Demo account full name (default: MedMate Demo)
    --password  Demo account password (default: env MEDMATE_DEMO_PASSWORD or DemoUser2026)
"""

import argparse
import datetime as dt
import json
import os
import sys
import urllib.error
import urllib.request

DEFAULT_API_URL = "http://127.0.0.1:8080"
DEFAULT_DEMO_NAME = "MedMate Demo"
DEFAULT_DEMO_EMAIL = "demo@medmate.local"
DEFAULT_DEMO_PASSWORD = os.environ.get("MEDMATE_DEMO_PASSWORD", "DemoUser2026")

# Dedicated high ID ranges prevent colliding with or overwriting real user records.
DEMO_MEDICINES = [
    {
        "medicine_id": 9001,
        "medicine_name": "Paracetamol 500mg",
        "quantity": 10,
        "expiry_date": "2026-10-31",
        "dosage_description": "1 tablet after meals as needed",
        "notes": "Demo record: expired fever/pain reliever.",
    },
    {
        "medicine_id": 9002,
        "medicine_name": "Cetirizine 10mg",
        "quantity": 15,
        "expiry_date": "2027-01-31",
        "dosage_description": "1 tablet at night",
        "notes": "Demo record: allergy relief.",
    },
    {
        "medicine_id": 9003,
        "medicine_name": "Vitamin C 500mg",
        "quantity": 30,
        "expiry_date": "2027-08-31",
        "dosage_description": "1 chewable tablet daily",
        "notes": "Demo record: daily immune support.",
    },
    {
        "medicine_id": 9004,
        "medicine_name": "Omeprazole 20mg",
        "quantity": 14,
        "expiry_date": "2027-03-31",
        "dosage_description": "1 capsule before breakfast",
        "notes": "Demo record: acidity management.",
    },
    {
        "medicine_id": 9005,
        "medicine_name": "Ibuprofen 200mg",
        "quantity": 12,
        "expiry_date": "2027-02-28",
        "dosage_description": "1 tablet with food",
        "notes": "Demo record: mild pain relief.",
    },
    {
        "medicine_id": 9006,
        "medicine_name": "Calcium 500mg",
        "quantity": 20,
        "expiry_date": "2026-12-31",
        "dosage_description": "1 tablet after dinner",
        "notes": "Demo record: near-expiry watch (14/30-day window).",
    },
    {
        "medicine_id": 9007,
        "medicine_name": "Antacid Tablets",
        "quantity": 8,
        "expiry_date": "2026-09-30",
        "dosage_description": "1-2 chewable tablets after meals",
        "notes": "Demo record: expired sample for alert check.",
    },
    {
        "medicine_id": 9008,
        "medicine_name": "ORS Sachets",
        "quantity": 6,
        "expiry_date": "2028-06-30",
        "dosage_description": "Dissolve 1 sachet in 1L clean water",
        "notes": "Demo record: oral rehydration salts.",
    },
]

DEMO_MEDICINE_IDS = [m["medicine_id"] for m in DEMO_MEDICINES]


def fmt_dt(value: dt.datetime) -> str:
    return value.strftime("%Y-%m-%d %H:%M")


def build_demo_doses(now: dt.datetime):
    """Build 14 realistic doses relative to the actual current date and time."""
    today = now.date()
    yesterday = today - dt.timedelta(days=1)

    def at_day_time(day: dt.date, hour: int, minute: int) -> dt.datetime:
        return dt.datetime(day.year, day.month, day.day, hour, minute)

    # Taken doses (4 completed) — guaranteed to be in the past
    taken_1 = at_day_time(yesterday, 8, 0)
    taken_2 = at_day_time(yesterday, 20, 0)
    taken_3 = (now - dt.timedelta(hours=5)).replace(second=0, microsecond=0)
    taken_4 = (now - dt.timedelta(hours=2)).replace(second=0, microsecond=0)

    # Missed doses (3 overdue > 60-minute grace period)
    missed_1 = at_day_time(yesterday, 13, 0)
    missed_2 = (now - dt.timedelta(hours=4)).replace(second=0, microsecond=0)
    missed_3 = (now - dt.timedelta(hours=2, minutes=30)).replace(second=0, microsecond=0)

    # Today's pending doses (2) — roll forward slightly if run very late at night
    pending_today_1 = now + dt.timedelta(hours=1)
    pending_today_2 = now + dt.timedelta(hours=3)
    pending_today_1 = pending_today_1.replace(minute=0, second=0, microsecond=0)
    if pending_today_1 <= now:
        pending_today_1 += dt.timedelta(hours=1)
    pending_today_2 = pending_today_1 + dt.timedelta(hours=2)

    # Future upcoming doses (5)
    up_1 = at_day_time(today + dt.timedelta(days=1), 8, 0)
    up_2 = at_day_time(today + dt.timedelta(days=1), 20, 0)
    up_3 = at_day_time(today + dt.timedelta(days=2), 9, 0)
    up_4 = at_day_time(today + dt.timedelta(days=3), 14, 0)
    up_5 = at_day_time(today + dt.timedelta(days=4), 8, 30)

    return [
        # (dose_id, medicine_id, scheduled_dt, mark_taken, taken_offset_minutes)
        (9101, 9004, fmt_dt(taken_1), True, 10),
        (9102, 9002, fmt_dt(taken_2), True, 15),
        (9103, 9003, fmt_dt(taken_3), True, 12),
        (9104, 9005, fmt_dt(taken_4), True, 8),
        (9105, 9006, fmt_dt(missed_1), False, 0),
        (9106, 9004, fmt_dt(missed_2), False, 0),
        (9107, 9003, fmt_dt(missed_3), False, 0),
        (9108, 9006, fmt_dt(pending_today_1), False, 0),
        (9109, 9002, fmt_dt(pending_today_2), False, 0),
        (9110, 9004, fmt_dt(up_1), False, 0),
        (9111, 9002, fmt_dt(up_2), False, 0),
        (9112, 9003, fmt_dt(up_3), False, 0),
        (9113, 9005, fmt_dt(up_4), False, 0),
        (9114, 9008, fmt_dt(up_5), False, 0),
    ]


def api_request(base_url: str, method: str, path: str, body=None, token: str = ""):
    url = base_url.rstrip("/") + path
    headers = {}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    data = None
    if body is not None:
        data = json.dumps(body).encode("utf-8")
        headers["Content-Type"] = "application/json"

    req = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=10) as resp:
            raw = resp.read().decode("utf-8")
            return resp.status, (json.loads(raw) if raw else {})
    except urllib.error.HTTPError as err:
        raw = err.read().decode("utf-8")
        parsed = {}
        if raw:
            try:
                parsed = json.loads(raw)
            except json.JSONDecodeError:
                parsed = {"error": raw}
        return err.code, parsed
    except urllib.error.URLError as err:
        raise SystemExit(
            f"ERROR: Could not connect to MedMate server at {base_url} ({err.reason}).\n"
            f"Start the C backend server first with: mingw32-make run"
        )


def ensure_demo_user_login(base_url: str, name: str, email: str, password: str, allow_register: bool) -> str:
    if allow_register:
        status, data = api_request(
            base_url,
            "POST",
            "/api/auth/register",
            {
                "full_name": name,
                "email": email,
                "password": password,
                "confirm_password": password,
            },
        )
        if status == 201:
            print(f"[CREATED] Demo user account: {email}")
        elif status == 409:
            print(f"[EXISTS]  Demo user account already exists: {email}")
        else:
            raise SystemExit(f"ERROR: Failed to register demo account ({status}): {data}")

    status, data = api_request(
        base_url,
        "POST",
        "/api/auth/login",
        {"email": email, "password": password},
    )
    if status != 200 or "token" not in data:
        raise SystemExit(
            f"ERROR: Could not sign in as demo user '{email}' (HTTP {status}): "
            f"{data.get('error', data)}"
        )
    return data["token"]


def seed(base_url: str, name: str, email: str, password: str) -> None:
    status, health = api_request(base_url, "GET", "/api/health")
    if status != 200 or not health.get("sqlite_connected"):
        raise SystemExit(f"ERROR: MedMate server is not healthy: {health}")

    token = ensure_demo_user_login(base_url, name, email, password, allow_register=True)

    try:
        meds_created = 0
        meds_skipped = 0
        for med in DEMO_MEDICINES:
            st, res = api_request(base_url, "POST", "/api/medicines", med, token)
            if st == 201:
                meds_created += 1
            elif st == 409:
                meds_skipped += 1
            else:
                raise SystemExit(f"ERROR: Failed adding medicine #{med['medicine_id']} ({st}): {res}")

        print(f"[MEDICINES] created={meds_created}, skipped_existing={meds_skipped}")

        now = dt.datetime.now()
        doses = build_demo_doses(now)
        doses_created = 0
        doses_skipped = 0
        taken_marked = 0

        for dose_id, med_id, sched_str, mark_taken, offset_min in doses:
            st, res = api_request(
                base_url,
                "POST",
                "/api/doses",
                {
                    "dose_id": dose_id,
                    "medicine_id": med_id,
                    "scheduled_date_time": sched_str,
                },
                token,
            )
            if st == 201:
                doses_created += 1
                if mark_taken:
                    sched_dt = dt.datetime.strptime(sched_str, "%Y-%m-%d %H:%M")
                    rec_dt = min(sched_dt + dt.timedelta(minutes=offset_min), now)
                    t_st, t_res = api_request(
                        base_url,
                        "PUT",
                        f"/api/doses/{dose_id}/taken",
                        {"recorded_date_time": fmt_dt(rec_dt)},
                        token,
                    )
                    if t_st == 200:
                        taken_marked += 1
                    else:
                        print(f"[WARN] Could not mark dose #{dose_id} taken ({t_st}): {t_res}")
            elif st == 409:
                doses_skipped += 1
            else:
                raise SystemExit(f"ERROR: Failed adding dose #{dose_id} ({st}): {res}")

        print(
            f"[DOSES] created={doses_created}, skipped_existing={doses_skipped}, "
            f"marked_taken={taken_marked}"
        )

        # Trigger missed-dose detection and print live dashboard summary
        _, missed = api_request(base_url, "GET", "/api/doses/missed", token=token)
        _, dashboard = api_request(base_url, "GET", "/api/dashboard", token=token)
        _, expiry_7 = api_request(base_url, "GET", "/api/expiry/summary?threshold=7", token=token)
        _, expiry_14 = api_request(base_url, "GET", "/api/expiry/summary?threshold=14", token=token)

        print(f"[MISSED] total_missed={missed.get('count')}, newly_marked={missed.get('newly_marked_missed')}")
        print("[DASHBOARD]", json.dumps(dashboard))
        print("[EXPIRY 7d]", json.dumps(expiry_7))
        print("[EXPIRY 14d]", json.dumps(expiry_14))
    finally:
        api_request(base_url, "POST", "/api/auth/logout", {}, token)


def cleanup(base_url: str, email: str, password: str) -> None:
    token = ensure_demo_user_login(base_url, "", email, password, allow_register=False)
    try:
        removed = 0
        absent = 0
        for med_id in DEMO_MEDICINE_IDS:
            st, res = api_request(base_url, "DELETE", f"/api/medicines/{med_id}", token=token)
            if st == 200:
                removed += 1
            elif st == 404:
                absent += 1
            else:
                raise SystemExit(f"ERROR: Failed deleting demo medicine #{med_id} ({st}): {res}")
        print(f"[CLEANUP] Removed {removed} demo medicine(s) (and their cascaded doses/history); {absent} already absent.")
        _, dashboard = api_request(base_url, "GET", "/api/dashboard", token=token)
        print("[DASHBOARD AFTER CLEANUP]", json.dumps(dashboard))
    finally:
        api_request(base_url, "POST", "/api/auth/logout", {}, token)


def main() -> int:
    parser = argparse.ArgumentParser(description="Seed or clean up MedMate demonstration records.")
    parser.add_argument("--api-url", default=DEFAULT_API_URL, help="MedMate server base URL")
    parser.add_argument("--name", default=DEFAULT_DEMO_NAME, help="Demo account full name")
    parser.add_argument("--email", default=DEFAULT_DEMO_EMAIL, help="Demo account email")
    parser.add_argument("--password", default=DEFAULT_DEMO_PASSWORD, help="Demo account password")
    parser.add_argument(
        "--cleanup",
        action="store_true",
        help="Delete ONLY the demo records (IDs 9001..9008 and their doses/history) from the demo account.",
    )
    args = parser.parse_args()

    if args.cleanup:
        cleanup(args.api_url, args.email, args.password)
    else:
        seed(args.api_url, args.name, args.email, args.password)
    return 0


if __name__ == "__main__":
    sys.exit(main())
