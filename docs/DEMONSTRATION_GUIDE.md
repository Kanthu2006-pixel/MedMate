# MedMate — Demonstration & Viva Guide

A concise step-by-step script for demonstrating **MedMate** in a college DSA mini-project evaluation.

---

## 1. Startup (Two PowerShell Terminals)

> Quote paths because `(dsa)` contains parentheses in PowerShell.

**Terminal 1 — Start the C Backend Server:**
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\backend"
mingw32-make run
```
Wait for: `Listening on: http://127.0.0.1:8080`.

**Terminal 2 — Serve the Website Frontend:**
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\frontend"
python -m http.server 5500 --bind 127.0.0.1
```
Open **`http://127.0.0.1:5500`** in Chrome or Edge.

---

## 2. Recommended Live Demo Sequence (5–7 Minutes)

1. **Dashboard Overview (`#dashboard`)**
   - Point out the clean light-themed layout, green `"System connected"` indicator in the sidebar, and live statistic cards loaded from SQLite + the C DSA engine.
2. **Medicine Inventory — Add & Search (`#medicines`)**
   - Click **+ Add Medicine**.
   - Optionally demonstrate the **Smart Medicine Scanner**: upload a clear medicine label photo and/or expiry photo, click **Scan Photos**, review/edit the extracted values, and click **Use Extracted Details**.
   - Add 3 varied medicines (one already expired, one expiring within 7 days, one valid for months) to showcase all three expiry states.
   - Type `para` (or any substring) in the search bar to demonstrate live filtering (powered by C **Linear Search**).
   - Edit a medicine's quantity and show the change persists immediately.
3. **Expiry Alerts (`#expiry`)**
   - Show the **Expired** warning banner, summary cards, and table ordered nearest-expiry-first (powered by C **Insertion Sort**).
   - Change **Near-expiry window** from `7 days` to `30 days` to show live re-classification.
4. **Dose Scheduler (`#doses`)**
   - Schedule two future doses *out of chronological order* (e.g., `09:00` first, then `08:00`). Show `08:00` automatically jumps to the top of **Upcoming Pending Doses** (powered by C **Binary Min Heap**).
   - Schedule one past dose (e.g., `2025-01-01 08:00`).
   - Click **Mark as Taken** on the `08:00` dose and verify it moves to `Taken`.
5. **Missed Doses & Reminders (`#missed`)**
   - Show the past dose automatically flagged **Missed**.
   - Highlight the medical safety advisory: *"Do not take an extra or double dose. Follow your prescribed instructions or consult a healthcare professional."*
   - Show remaining upcoming reminders listed in scheduled order (powered by C **FIFO Queue**).
6. **Dose History (`#history`) & Persistence Proof**
   - Show both the `Taken` and `Missed` events with resolved medicine names.
   - Refresh the browser (`Ctrl + R`), or stop & restart `medmate.exe` — every record remains intact in `database/medmate.db` with zero duplicates.
7. **Settings (`#settings`) & Mobile View**
   - Click **Check Connection** to show live server & database status.
   - Briefly toggle browser responsive mode (`F12 → Ctrl+Shift+M`, ~390px width) to show the mobile drawer and responsive layout.

---

## 3. Optional Terminal Proof of C DSA Unit Tests

If the evaluator asks to see the genuine C DSA tests directly:
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\backend"
mingw32-make test
.\build\medmate.exe --demo
```

---

## 4. Quick Viva Q&A

- **Why use a Singly Linked List for medicines?** Dynamic memory allocation allows adding and deleting medicines without a fixed array size limit.
- **Why use a Binary Min Heap for doses?** The earliest upcoming dose is always at the root (`O(1)` peek, `O(log n)` insert/extract).
- **Why use a FIFO Queue for reminders?** Ensures reminders are processed strictly in First In, First Out order (`O(1)` enqueue/dequeue).
- **Why Insertion Sort?** Simple, stable, genuine in-place sorting algorithm with `O(n)` best-case performance on nearly sorted expiry lists and zero reliance on `qsort()`.
- **How does persistence work?** SQLite is the source of truth using prepared statements and foreign keys. Writes commit to SQLite first, then synchronize in-memory DSA structures; restarting reloads clean state without duplicates.
- **How does the Smart Medicine Scanner stay safe?** It runs Tesseract.js locally in the browser, distinguishes `MFG` from `EXP`, never guesses ambiguous or month-only dates, and always requires user review before saving.
