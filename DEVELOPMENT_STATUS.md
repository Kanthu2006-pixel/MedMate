# MedMate — Development Status

**Project Name:** MedMate  
**Full Title:** MedMate – Medication Expiry and Missed Dose Prevention System  
**Current Status:** **Phase 4 Final Audit Complete — Submission Ready**  
**Last Updated:** 2026-12-19

---

## 1. Completed Phases

- [x] **Phase 1 — C DSA Engine:** Singly Linked List, Binary Min Heap, FIFO Queue, Leap-year expiry detection, Insertion Sort, Linear Search, Dose Status Tracker & History Linked List.
- [x] **Phase 2 — SQLite & C HTTP REST API:** Vendored SQLite 3.55.0 amalgamation (`backend/third_party/sqlite/`), prepared statements, transactions, FK constraints, safe JSON writer & strict parser, Winsock2 HTTP/1.1 server with CORS.
- [x] **Phase 3 — Light-Themed Web Frontend:** Dashboard, Medicine Inventory (CRUD + live search), Expiry Alerts, Dose Scheduler, Missed Doses & Reminders (with safe medical advisory), Dose History timeline, Settings (System Status).
- [x] **Phase 3.1 — UI Cleanup:** Removed all user-visible developer/C/DSA/SQLite implementation text; fixed search bar icon padding overlap, sidebar connection status sync (`window.MedMateApp`), modal scrolling, table wrapping, and mobile toolbar layout.
- [x] **Smart Medicine Scanner (OCR):** Browser-based Tesseract.js v5 integration inside Add Medicine modal with two photo slots, previews, Replace/Remove, MFG vs. EXP separation, ambiguity/month-only handling, editable review panel, and confirmation before overwrite.
- [x] **Phase 4 — Final Audit & Documentation:** Verified DSA code authenticity, ran all 8 backend suites, ran 16 live API & restart-persistence checks, checked 9/9 JS files + DOM bindings + technical-term leaks + 11/11 OCR parser groups, and created final submission docs.
- [x] **User Authentication & Multi-User Isolation:** Windows CNG (`bcrypt.dll`) PBKDF2-HMAC-SHA256 (100,000 iterations, unique 16-byte random salt), 256-bit CSPRNG session tokens stored as SHA-256 digests in SQLite (`sessions`, 24h expiry), non-destructive `user_id` migration (`0` = legacy isolated), per-user ownership enforcement across all endpoints (`401`/`404`), Registration/Login UI with show/hide password toggles, sidebar user profile + Logout, `9/9` backend tests + live HTTP isolation checks passed.

---

## 2. Final Verification Summary

| Check | Result |
|---|---|
| C Backend & DSA Build (`mingw32-make all`) | **0 warnings, 0 errors** |
| All 8 Backend Test Suites (`mingw32-make test`) | **8/8 PASS** |
| Isolated Live API + Restart Persistence Audit (`:8091`) | **16/16 PASS** (0 duplicates on restart) |
| Genuine DSA Check (no `qsort`, no built-in PQ) | **PASS** |
| Frontend JS Syntax (`node --check`) | **9/9 PASS** |
| DOM `getElementById()` Binding Check | **PASS (0 missing IDs)** |
| Technical-Term Leak Scan (UI text) | **PASS (0 leaks)** |
| OCR Extraction Parser Suite (`scanner.js`) | **11/11 PASS (19 assertions)** |
| Interactive Chrome visual & camera/photo OCR check | **Manual check required** (Chrome remote debugging disabled on host) |

---

## 3. Submission Documentation

- [README.md](README.md)
- [docs/DSA_IMPLEMENTATION.md](docs/DSA_IMPLEMENTATION.md)
- [docs/PROJECT_REPORT.md](docs/PROJECT_REPORT.md)
- [docs/TESTING_REPORT.md](docs/TESTING_REPORT.md)
- [docs/DEMONSTRATION_GUIDE.md](docs/DEMONSTRATION_GUIDE.md)

---

## 4. Known Limitations

- **MinGW GCC 6.3.0:** Uses `-std=c11` by default (override with `CSTD=-std=c17` on GCC 8+).
- **Single-threaded HTTP server:** Intentional for local single-user demonstration without concurrent races on in-memory DSA structures.
- **OCR first-scan network dependency:** Tesseract.js downloads from jsDelivr on first scan; manual entry always works offline.
- **Real packaging photos:** Embossed/glossy foils may reduce OCR accuracy; user confirmation is always required before saving.
- **Automated Chrome visual QA unavailable:** `DevToolsActivePort` not enabled on host — do a manual visual pass on `http://127.0.0.1:5500` before presenting.
