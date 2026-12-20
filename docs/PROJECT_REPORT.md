# MedMate — Complete Project Report

**Title:** MedMate – Medication Expiry and Missed Dose Prevention System  
**Category:** Data Structures and Algorithms (DSA) Mini Project  
**Tech Stack:** C (C11/C17-compatible), SQLite 3.55.0, Winsock2 HTTP/1.1, HTML/CSS/JavaScript, Tesseract.js v5 (Browser OCR)

---

## 1. Problem Statement

Households and patients frequently keep multiple medications stored in strips, bottles, or boxes. Two common safety risks arise from manual tracking:

1. **Unnoticed expiry dates:** Expired medicines lose effectiveness or pose health risks when not tracked and sorted by remaining shelf life.
2. **Missed or irregular doses:** Without chronological scheduling and timely overdue tracking, doses are forgotten—and users may mistakenly consider taking an extra/double dose to catch up.

Existing spreadsheets or basic note apps do not enforce unique records, leap-year-accurate expiry comparisons, chronological dose prioritization, or safe missed-dose guidance.

---

## 2. Proposed Solution

**MedMate** is a lightweight, local-first medication management system powered by a genuine **C backend DSA engine** connected to **SQLite** persistence and a clean, light-themed **web interface**.

It helps users:
- Maintain accurate medicine records with validation and duplicate protection.
- Scan medicine packaging photos in the browser (OCR) to auto-fill **Medicine Name** and **Expiry Date** with mandatory user review before saving.
- Automatically identify **Expired**, **Near Expiry**, and **Valid** medicines sorted nearest-first.
- Schedule doses ordered chronologically by a Min Heap and view pending reminders in FIFO order.
- Mark doses as **Taken**, detect overdue **Missed** doses after a grace period, and display a safe non-doubling advisory.
- Review a persistent chronological history of medication activity.

---

## 3. System Architecture

```text
+-------------------------------------------------------------------+
|                  Browser Frontend (HTML / CSS / JS)               |
|  Dashboard | Medicines | Expiry | Doses | Missed | History | Set. |
|          + Smart Medicine Scanner (Tesseract.js OCR)              |
+---------------------------------+---------------------------------+
                                  | HTTP / JSON (127.0.0.1:8080)
                                  v
+-------------------------------------------------------------------+
|               C HTTP REST API Server (server.c / api.c)           |
|      Winsock2 HTTP/1.1 | CORS | Safe JSON Parser & Serializer     |
+---------------------------------+---------------------------------+
                                  |
             +--------------------+--------------------+
             v                                         v
+-------------------------------+         +-------------------------+
|       C DSA Engine Layer      |         |   SQLite 3.55.0 DB      |
|  - Singly Linked List (Meds)  | <-----> |  - medicines            |
|  - Binary Min Heap (Doses)    |  Sync   |  - dose_schedules       |
|  - FIFO Queue (Reminders)     |         |  - dose_history         |
|  - Insertion Sort & Search    |         |  (Prepared Statements,  |
|  - History Linked List        |         |   FKs & Transactions)   |
+-------------------------------+         +-------------------------+
```

**Design Guarantee:** All core DSA structures, sorting, searching, date calculations, and business rules reside strictly in C. SQLite is the persistent source of truth; writes persist to SQLite *first* (using transactions for multi-table changes) and only then update in-memory DSA structures.

---

## 4. Features Overview

1. **Dashboard:** Live counts for total/active/expired/near-expiry medicines, today's/taken/pending/missed doses, upcoming reminders, expiry progress bar, upcoming dose preview, recent expiry alerts, and quick actions.
2. **Medicine Inventory:** Full CRUD with modals, delete confirmation, debounced live search (`?search=`), strict date/quantity validation, and user-friendly messaging.
3. **Smart Medicine Scanner:** Two independent photo upload zones (**Medicine Name Photo** and **Expiry Date Photo**), JPG/JPEG/PNG validation (≤15 MB), previews with Replace/Remove, drag-and-drop, canvas contrast preprocessing, editable review panel, candidate selection chips, and confirmation before overwriting manual entries.
4. **Expiry Alerts:** Summary cards, configurable near-expiry threshold (`7`/`14`/`30`/`60` days), expired safety warning banner, and nearest-first sorted table.
5. **Dose Scheduler:** Schedule doses for saved medicines, view pending doses ordered earliest-first, view all doses, and mark pending doses as taken.
6. **Missed Doses & Reminders:** Overdue detection beyond a 60-minute grace period, prominent safe medical advisory (*"Do not take an extra or double dose. Follow your prescribed instructions or consult a healthcare professional."*), and upcoming reminders list.
7. **Dose History:** Chronological timeline combining dose history records with resolved medicine names.
8. **Settings:** Clean application information, live service/database availability check, and safety reminder.

---

## 5. DSA Concepts & Actual Usage

- **Singly Linked List** (`linked_list.c`): Dynamic medicine inventory (`addMedicine`, `updateMedicine`, `deleteMedicine`, `searchMedicineById`, `searchMedicineByName`, `freeMedicineList`).
- **Binary Min Heap** (`heap.c`): Array-backed priority queue of pending doses ordered by earliest `YYYY-MM-DD HH:MM` using custom `heapifyUp()` and `heapifyDown()`. Displaying upcoming doses clones the heap so order is shown non-destructively.
- **FIFO Queue** (`queue.c`): Linked-list queue of upcoming medication reminders rebuilt from the earliest pending doses in strict First In, First Out order (`enqueueReminder`, `dequeueReminder`, `freeQueue`).
- **Insertion Sort** (`search_sort.c`): Genuine array-pointer and in-place linked-list Insertion Sort (no `qsort`) ordering medicines by nearest expiry date first.
- **Linear Search** (`search_sort.c`, `linked_list.c`): Exact ID lookup, case-insensitive exact name lookup, and substring search (`?search=`) over the linked list.
- **History Linked List** (`dose_tracker.c`): Head/tail singly linked list providing O(1) chronological appends for taken and missed dose events.
- **Exact Gregorian Date Math** (`expiry.c`): Proleptic Gregorian day-number calculation handling month lengths and leap years (`2000`/`2024` leap vs. `1900`/`2026` non-leap) without timezone or 32-bit epoch errors.

---

## 6. Database Design (`database/schema.sql`)

Three normalized SQLite tables with `PRAGMA foreign_keys = ON`:

1. **`medicines`:** `medicine_id` (PK), `medicine_name` (NOT NULL, non-blank), `quantity` (CHECK >= 0), `expiry_date` (`YYYY-MM-DD`), `dosage_description`, `notes`. Indexed on `expiry_date`.
2. **`dose_schedules`:** `dose_id` (PK), `medicine_id` (FK → `medicines` ON DELETE CASCADE), `scheduled_date_time` (`YYYY-MM-DD HH:MM`), `status` (`Pending` | `Taken` | `Missed`). Indexed on `scheduled_date_time`.
3. **`dose_history`:** `history_id` (PK AUTOINCREMENT), `dose_id`, `medicine_id` (FK → `medicines` ON DELETE CASCADE), `scheduled_date_time`, `recorded_date_time`, `status` (`Taken` | `Missed`), `note`. Indexed on `dose_id`.

---

## 7. API Architecture (`127.0.0.1:8080`)

- `GET /api/health` — Service & SQLite connection status
- `GET /api/medicines`, `GET /api/medicines?search=...`, `GET /api/medicines/{id}`, `POST /api/medicines`, `PUT /api/medicines/{id}`, `DELETE /api/medicines/{id}`
- `GET /api/expiry?threshold=N`, `GET /api/expiry/summary?threshold=N`
- `GET /api/doses`, `POST /api/doses`, `PUT /api/doses/{id}/taken`, `GET /api/doses/upcoming`, `GET /api/doses/missed`
- `GET /api/reminders`, `GET /api/history`, `GET /api/dashboard`

HTTP status codes strictly follow REST semantics: `200`, `201`, `204` (CORS preflight), `400`, `404`, `405`, `409`, `413`, `500`. All strings are safely JSON-escaped (`json_utils.c`), and request payloads are validated by a strict recursive JSON parser.

---

## 8. OCR Workflow (Smart Medicine Scanner)

1. User clicks **+ Add Medicine** and uploads a **Medicine Name Photo**, an **Expiry Date Photo**, or both (JPG/JPEG/PNG, max 15 MB).
2. Clicking **Scan Photos** lazy-loads Tesseract.js v5 (English) in the browser—no image is uploaded to any server.
3. Images undergo lightweight grayscale contrast preprocessing and optional upscaling on a temporary canvas.
4. Extracted text is analyzed by strict parsers:
   - Medicine name extractor filters packaging noise, scores dosage strengths, and surfaces alternative candidate chips.
   - Expiry extractor isolates `EXP`/`Expiry`/`Use Before` labels from `MFG`/`MFD` dates, parses full & month-year formats, flags ambiguous dates, and refuses to invent a day when only `MM/YYYY` or `MM/YY` is printed (since the backend requires a full `YYYY-MM-DD` date).
5. User reviews, optionally edits, and clicks **Use Extracted Details** (with overwrite confirmation if fields already contain text), fills quantity/dosage/notes, and saves through the standard Add Medicine API.
6. Temporary image previews (`URL.createObjectURL`) are revoked on replace, remove, save, and modal close.

---

## 9. Known Limitations

- **Compiler standard flag:** Local MinGW GCC 6.3.0 supports `-std=c11` (not `-std=c17`); all source code is strict C11/C17-compatible and accepts `CSTD=-std=c17` on GCC 8+.
- **Single-threaded local HTTP server:** Sequential request handling prevents concurrent mutation races on in-memory DSA structures and is ideal for local single-user demonstration.
- **OCR first-scan network access:** Tesseract.js and its English model download from jsDelivr CDN on the first scan (browser-cached thereafter). Manual entry always works offline.
- **Real-world foil/glare OCR:** Curved or reflective packaging can lower recognition confidence; user confirmation is always required before saving.
- **Manual visual check pending:** Automated Chrome visual inspection could not attach on this machine because Chrome remote debugging (`DevToolsActivePort`) was disabled.

---

## 10. Conclusion

MedMate demonstrates how foundational C data structures and algorithms—Linked List, Binary Min Heap, FIFO Queue, Insertion Sort, and Linear Search—directly power a real, persistent, user-friendly medication safety application combining SQLite storage, a custom HTTP REST API, a responsive light-themed web interface, and client-side OCR scanning.
