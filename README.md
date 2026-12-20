# MedMate

**MedMate – Medication Expiry and Missed Dose Prevention System**

A full-stack **DSA Mini Project** built with a genuine **C data structures and algorithms engine**, **SQLite** persistent storage (vendored official amalgamation), a lightweight **Winsock2 C HTTP REST API**, a responsive **light-themed web interface** (HTML, CSS, JavaScript), and a browser-based **Smart Medicine Scanner** powered by Tesseract.js OCR.

---

## Key Features

- **Medicine Inventory:** Add, view, edit, delete, and search medicines with strict input and date validation.
- **Smart Medicine Scanner (OCR):** Upload medicine packaging photos (JPG, JPEG, PNG) to extract medicine name and expiry date in the browser, review and edit results, and confirm before saving.
- **Expiry Alerts:** Automatically classifies medicines as **Valid**, **Near Expiry** (configurable window: 7, 14, 30, or 60 days), or **Expired** using exact leap-year-aware date math, sorted nearest-expiry-first.
- **Dose Scheduler:** Schedule doses for saved medicines, view upcoming doses in chronological order, and mark doses as taken.
- **Missed Doses & Reminders:** Detects overdue pending doses after a 60-minute grace period, displays a prominent medical safety advisory (never recommending a double dose), and lists pending reminders in scheduled order.
- **Dose History:** Chronological timeline of taken and missed medication events.
- **Dashboard & System Status:** Live statistics computed directly from the backend and SQLite, plus a clean Settings page with connection status checks.

---

## Core Data Structures & Algorithms (in C)

| DSA Concept | File(s) | Purpose |
|---|---|---|
| **Singly Linked List** | `backend/linked_list.c`, `backend/medicine.c` | Dynamic medicine inventory (CRUD + unique IDs) |
| **Binary Min Heap** | `backend/heap.c` | Dose scheduling ordered by earliest `YYYY-MM-DD HH:MM` |
| **FIFO Queue** | `backend/queue.c` | Medication reminders processed in First In, First Out order |
| **Insertion Sort** | `backend/search_sort.c` | Sorting medicines by nearest expiry date (array & in-place list) |
| **Linear Search** | `backend/search_sort.c`, `backend/linked_list.c` | Lookup by ID, case-insensitive name, and partial substring |
| **History Linked List** | `backend/dose_tracker.c` | O(1) tail-appended audit log of taken/missed doses |

---

## Project Structure

```text
MedMate(dsa)/
├── backend/
│   ├── main.c                  # Server & standalone DSA demo entry point
│   ├── medicine.h / .c         # Medicine model & validation
│   ├── linked_list.h / .c      # Singly Linked List
│   ├── heap.h / .c             # Binary Min Heap
│   ├── queue.h / .c            # FIFO Queue
│   ├── expiry.h / .c           # Leap-year date math & expiry classification
│   ├── search_sort.h / .c      # Insertion Sort & Linear Search
│   ├── dose_tracker.h / .c     # Dose status tracking & History Linked List
│   ├── database.h / .c         # SQLite prepared statements & transactions
│   ├── json_utils.h / .c       # Safe JSON writer & strict parser
│   ├── api.h / .c              # REST API router & SQLite <-> DSA sync
│   ├── server.h / .c           # Winsock2 HTTP/1.1 server with CORS
│   ├── third_party/sqlite/     # Official SQLite 3.55.0 amalgamation + MinGW compat header
│   └── Makefile
├── frontend/
│   ├── index.html              # Light-themed SPA shell + Add Medicine scanner modal
│   ├── css/style.css           # Core styles
│   ├── css/responsive.css      # Tablet & mobile layout rules
│   ├── assets/icons/logo.svg   # Logo & favicon
│   └── js/                     # api.js, app.js, dashboard.js, medicines.js, expiry.js,
│                               # doses.js, history.js, scanner.js, settings.js
├── tests/                      # 6 Phase 1 DSA suites + database_test.c + api_test.c
├── database/
│   ├── schema.sql              # Normalized SQLite schema
│   └── medmate.db              # Persistent SQLite database (created on server start)
├── docs/
│   ├── DSA_IMPLEMENTATION.md
│   ├── PROJECT_REPORT.md
│   ├── TESTING_REPORT.md
│   └── DEMONSTRATION_GUIDE.md
├── DEVELOPMENT_STATUS.md
└── README.md
```

---

## Build, Test & Run (Windows PowerShell)

> **Important:** Because the folder name contains parentheses `(dsa)`, always quote the full path in PowerShell or use relative `cd backend` / `cd frontend`.

### 1. Build & Run All 8 Backend Tests
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\backend"
mingw32-make all
mingw32-make test
```

### 2. Start the MedMate C Server (`http://127.0.0.1:8080`)
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\backend"
mingw32-make run
```

*(Optional standalone DSA demo without starting the server: `.\build\medmate.exe --demo`)*

### 3. Launch the Website (`http://127.0.0.1:5500`)
In a **second PowerShell terminal**:
```powershell
cd "C:\Users\Kanth\Projects\MedMate(dsa)\frontend"
python -m http.server 5500 --bind 127.0.0.1
```
Open **`http://127.0.0.1:5500`** in your browser.

---

## Documentation Index

- [docs/DSA_IMPLEMENTATION.md](docs/DSA_IMPLEMENTATION.md) — Detailed C DSA structures, algorithms, and complexity analysis
- [docs/PROJECT_REPORT.md](docs/PROJECT_REPORT.md) — Complete academic mini-project report
- [docs/TESTING_REPORT.md](docs/TESTING_REPORT.md) — Executed test suites, live audit results, and limitations
- [docs/DEMONSTRATION_GUIDE.md](docs/DEMONSTRATION_GUIDE.md) — Step-by-step viva/demo walkthrough and Q&A
- [DEVELOPMENT_STATUS.md](DEVELOPMENT_STATUS.md) — Final phase status summary

---

## Medical Safety Notice

MedMate never recommends taking an extra or double dose after a missed dose. When a dose is marked missed, MedMate only advises following prescribed instructions or consulting a healthcare professional.
