# MedMate — Data Structures and Algorithms Implementation

**Project:** MedMate – Medication Expiry and Missed Dose Prevention System  
**Status:** Final Submission Ready (Phases 1–4 Complete)

All core data structures and algorithms are genuinely implemented in standard C (no built-in sorting functions, no built-in priority queues, no JavaScript/Python replacements).

---

## 0. Integration with SQLite, REST API & Browser OCR

- **SQLite Synchronization (`backend/api.c`, `backend/database.c`):** On startup, `appReloadFromDb()` hydrates the `MedicineList` (Linked List), `DoseMinHeap` (Pending doses only), `ReminderQueue` (rebuilt chronologically in FIFO order), and `DoseHistoryList` directly from SQLite. All mutations write to SQLite first (inside transactions for multi-table updates) before updating in-memory structures.
- **REST API Exposure (`backend/server.c`, `backend/api.c`):** Endpoints expose the live DSA structures over `http://127.0.0.1:8080/api/*` using safe JSON serialization and strict validation.
- **Smart Medicine Scanner (`frontend/js/scanner.js`):** Runs browser-based Tesseract.js OCR purely as an input assistant for the Add Medicine form; confirmed records are always validated and stored via the C backend and SQLite.

---

## 1. Singly Linked List — Medicine Inventory

- **Source:** [`backend/medicine.h`](../backend/medicine.h), [`backend/medicine.c`](../backend/medicine.c), [`backend/linked_list.h`](../backend/linked_list.h), [`backend/linked_list.c`](../backend/linked_list.c)
- **Structure:** `Medicine` node (`medicine_id`, `medicine_name`, `quantity`, `expiry_date`, `dosage_description`, `notes`, `next`) managed by `MedicineList` (`head`, `count`).
- **Why used:** Supports dynamic inventory growth/shrinkage without a fixed upper limit on medicine records.

| Function | Time Complexity | Description |
|---|---|---|
| `initializeMedicineList()` | $O(1)$ | Initializes empty list (`head = NULL`, `count = 0`). |
| `addMedicine()` | $O(n)$ | Validates inputs, enforces unique `medicine_id`, allocates node with `malloc`, appends at tail. |
| `displayMedicines()` | $O(n)$ | Prints formatted table; handles empty list safely. |
| `searchMedicineById()` | $O(n)$ | Linear scan over linked-list nodes by ID. |
| `searchMedicineByName()` | $O(n)$ | Case-insensitive Linear Search by exact medicine name. |
| `updateMedicine()` | $O(n)$ | Validates inputs and updates matching node in place. |
| `deleteMedicine()` | $O(n)$ | Unlinks head, middle, or tail node and calls `free()`. |
| `freeMedicineList()` | $O(n)$ | Frees every dynamically allocated node and resets metadata. |

---

## 2. Binary Min Heap — Dose Scheduling

- **Source:** [`backend/heap.h`](../backend/heap.h), [`backend/heap.c`](../backend/heap.c)
- **Structure:** `Dose` (`dose_id`, `medicine_id`, `scheduled_date_time`, `status`) stored in dynamic array-backed `DoseMinHeap` (`data`, `size`, `capacity`).
- **Ordering invariant:** Parent node's `scheduled_date_time` is always less than or equal to both children's (`left = 2i + 1`, `right = 2i + 2`). Ties break deterministically by `dose_id`.
- **Why used:** Guarantees the earliest upcoming dose is always accessible at the heap root (`data[0]`).

| Function | Time Complexity | Description |
|---|---|---|
| `initializeHeap()` | $O(1)$ | Allocates heap buffer of requested capacity. |
| `insertDose()` | $O(\log n)$ | Validates date/time, checks capacity and duplicate ID, appends, calls `heapifyUp()`. |
| `peekEarliestDose()` | $O(1)$ | Reads root element without removing it. |
| `extractEarliestDose()` | $O(\log n)$ | Removes root, moves last element to root, calls `heapifyDown()`. |
| `heapifyUp()` | $O(\log n)$ | Restores min-heap property upward after insertion. |
| `heapifyDown()` | $O(\log n)$ | Restores min-heap property downward after extraction. |
| `displayUpcomingDoses()` | $O(n \log n)$ | Clones heap and extracts in chronological order (non-destructive). |

---

## 3. FIFO Queue — Reminder Management

- **Source:** [`backend/queue.h`](../backend/queue.h), [`backend/queue.c`](../backend/queue.c)
- **Structure:** Linked-list queue `ReminderQueue` (`front`, `rear`, `count`) holding `Reminder` entries (`dose_id`, `medicine_id`, `reminder_message`, `scheduled_time`).
- **Why used:** Processes triggered medication reminders strictly in First In, First Out order without fixed array wrap-around limits.

| Function | Time Complexity | Description |
|---|---|---|
| `initializeQueue()` | $O(1)$ | Sets `front = rear = NULL`, `count = 0`. |
| `enqueueReminder()` | $O(1)$ | Validates input, allocates node, appends to `rear`. |
| `dequeueReminder()` | $O(1)$ | Removes from `front`, frees node, resets `rear = NULL` if drained. |
| `displayPendingReminders()` | $O(n)$ | Prints queued reminders in FIFO order. |
| `isQueueEmpty()` | $O(1)$ | Checks empty state safely. |
| `freeQueue()` | $O(n)$ | Frees all queued nodes. |

---

## 4. Sorting and Searching — Expiry & Lookup

- **Source:** [`backend/search_sort.h`](../backend/search_sort.h), [`backend/search_sort.c`](../backend/search_sort.c), [`backend/expiry.h`](../backend/expiry.h), [`backend/expiry.c`](../backend/expiry.c)

### Sorting: Insertion Sort (no `qsort`)
- `insertionSortMedicinesByExpiry()`: array-based Insertion Sort over `Medicine *` pointers (nearest expiry first, tie-break by `medicine_id`). $O(n^2)$ worst case, $O(n)$ already sorted, $O(1)$ extra space.
- `sortMedicineListByExpiry()`: genuine in-place linked-list Insertion Sort that detaches and re-links existing nodes in ascending expiry order.
- `getMedicinesSortedByExpiry()`: non-destructive helper returning sorted pointers without modifying linked-list order.

### Searching: Linear Search
- `linearSearchById()`: scans linked list node by node for matching `medicine_id`.
- `linearSearchByName()`: case-insensitive exact match scan.
- `linearSearchByNameContains()`: case-insensitive substring match scan returning multiple matches.

### Calendar & Expiry Logic
- Format: `YYYY-MM-DD` (dates) and `YYYY-MM-DD HH:MM` (24-hour date-times).
- Strict Gregorian leap-year check: `(year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)`.
- Exact day arithmetic via Howard Hinnant's proleptic Gregorian day number (`dateToDays()`), avoiding timezone/DST bugs and 32-bit epoch limits.
- Classification (default threshold `7` days):
  - `days_remaining < 0` → `Expired`
  - `0 <= days_remaining <= threshold` → `Near Expiry`
  - `days_remaining > threshold` → `Valid`

---

## 5. Dose Status Tracking & History

- **Source:** [`backend/dose_tracker.h`](../backend/dose_tracker.h), [`backend/dose_tracker.c`](../backend/dose_tracker.c)
- **History Structure:** `DoseHistoryList` (singly linked list with `head` and `tail` pointers for $O(1)$ append).
- **Safety Rules:**
  - Only `Pending` doses can transition to `Taken` or `Missed`.
  - Completed (`Taken`) doses are never flagged overdue or overwritten as `Missed`.
  - Overdue detection compares elapsed minutes against a configurable grace period (default `60` minutes).
  - Missed-dose messages strictly state: *"Do not take an extra or double dose. Follow your prescribed instructions or consult a healthcare professional."*
