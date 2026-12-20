#include "api.h"
#include "database.h"
#include "dose_tracker.h"
#include "expiry.h"
#include "heap.h"
#include "linked_list.h"
#include "queue.h"
#include "search_sort.h"
#include "server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void runDemo(void) {
    printf("================================================================\n");
    printf("  MedMate - Medication Expiry and Missed Dose Prevention System\n");
    printf("  Phase 1/2: C Backend & DSA Engine Demonstration\n");
    printf("================================================================\n\n");

    const char *demo_date = "2026-12-19";
    const char *demo_now  = "2026-12-19 10:30";

    MedicineList medicines;
    DoseMinHeap doses;
    ReminderQueue reminders;
    DoseHistoryList history;

    initializeMedicineList(&medicines);
    initializeHeap(&doses, 32);
    initializeQueue(&reminders);
    initializeDoseHistory(&history);

    addMedicine(&medicines, 101, "Amoxicillin 500mg", 14, "2026-12-23",
                "1 capsule every 8 hours", "Complete full course");
    addMedicine(&medicines, 102, "Paracetamol 500mg", 20, "2027-06-15",
                "1 tablet after meals", "For fever/pain");
    addMedicine(&medicines, 103, "Cetirizine 10mg", 5, "2026-12-10",
                "1 tablet at night", "Expired sample check");
    addMedicine(&medicines, 104, "Vitamin D3 60000 IU", 4, "2026-12-26",
                "1 capsule weekly", "Take with milk");

    printf("[1] Medicine Inventory (Singly Linked List):\n");
    displayMedicines(&medicines);
    printf("\n");

    printf("[2] Sorting by Nearest Expiry Date (Insertion Sort):\n");
    sortMedicineListByExpiry(&medicines);
    displayExpiryReport(&medicines, demo_date, DEFAULT_NEAR_EXPIRY_DAYS);
    printf("\n");

    printf("[3] Linear Search Demonstration:\n");
    Medicine *found = linearSearchByName(&medicines, "paracetamol 500mg");
    if (found != NULL) {
        printf("Found by name: ID=%d, Name=%s, Expiry=%s\n\n",
               found->medicine_id, found->medicine_name, found->expiry_date);
    }

    Dose d1 = {1, 101, "2026-12-19 14:00", DOSE_PENDING};
    Dose d2 = {2, 102, "2026-12-19 08:00", DOSE_PENDING};
    Dose d3 = {3, 104, "2026-12-19 09:00", DOSE_PENDING};
    Dose d4 = {4, 101, "2026-12-19 22:00", DOSE_PENDING};
    insertDose(&doses, &d1);
    insertDose(&doses, &d2);
    insertDose(&doses, &d3);
    insertDose(&doses, &d4);

    printf("[4] Scheduled Doses (Min Heap, earliest first):\n");
    displayUpcomingDoses(&doses);
    printf("\n");

    Reminder r1 = {2, 102, "Take Paracetamol 500mg (1 tablet after meals)", "2026-12-19 08:00"};
    Reminder r2 = {3, 104, "Take Vitamin D3 60000 IU (1 capsule with milk)", "2026-12-19 09:00"};
    Reminder r3 = {1, 101, "Take Amoxicillin 500mg (1 capsule)", "2026-12-19 14:00"};
    enqueueReminder(&reminders, &r1);
    enqueueReminder(&reminders, &r2);
    enqueueReminder(&reminders, &r3);

    printf("[5] Pending Reminders (FIFO Queue):\n");
    displayPendingReminders(&reminders);
    printf("\n");

    printf("[6] Dose Status Tracking (Current time: %s, Grace: %d min):\n",
           demo_now, DEFAULT_MISSED_GRACE_MINUTES);
    markDoseAsTaken(&doses, &history, 2, "2026-12-19 08:15");
    size_t missed_count = 0;
    processMissedDoses(&doses, &history, demo_now, DEFAULT_MISSED_GRACE_MINUTES, &missed_count);
    printf("Overdue pending doses marked as Missed: %lu\n", (unsigned long)missed_count);
    if (missed_count > 0) {
        printf("Safety Notice: %s\n", MISSED_DOSE_ADVISORY);
    }
    printf("\nDose History:\n");
    displayDoseHistory(&history);
    printf("\n");

    printf("[7] SQLite Persistence Status: %s\n",
           dbIsAvailable() ? "ENABLED (SQLite amalgamation compiled in)"
                           : dbResultToString(DB_ERR_UNAVAILABLE));

    freeMedicineList(&medicines);
    freeHeap(&doses);
    freeQueue(&reminders);
    freeDoseHistory(&history);
}

static void printUsage(const char *prog) {
    printf("Usage: %s [options]\n"
           "  --server              Start HTTP REST API server (default)\n"
           "  --demo                Run Phase 1 standalone DSA demonstration\n"
           "  --host <ip>           Bind address (default: %s)\n"
           "  --port <port>         TCP port (default: %d)\n"
           "  --db <path>           SQLite database file (default: %s)\n"
           "  --version             Show version information\n"
           "  --help                Show this help\n",
           prog, MEDMATE_DEFAULT_HOST, MEDMATE_DEFAULT_PORT, MEDMATE_DEFAULT_DB_PATH);
}

int main(int argc, char *argv[]) {
    bool demo_mode = false;
    const char *env_host = getenv("MEDMATE_HOST");
    const char *env_db = getenv("MEDMATE_DB_PATH");
    const char *env_port = getenv("PORT");

    const char *host = (env_host != NULL && env_host[0] != '\0') ? env_host : MEDMATE_DEFAULT_HOST;
    const char *db_path = (env_db != NULL && env_db[0] != '\0') ? env_db : MEDMATE_DEFAULT_DB_PATH;
    int port = (env_port != NULL && atoi(env_port) > 0) ? atoi(env_port) : MEDMATE_DEFAULT_PORT;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--version") == 0) {
            printf("MedMate Backend Phase 2 (SQLite %s + C HTTP REST API)\n",
                   dbIsAvailable() ? "Enabled" : "Disabled");
            return 0;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printUsage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--demo") == 0) {
            demo_mode = true;
        } else if (strcmp(argv[i], "--server") == 0) {
            demo_mode = false;
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--host") == 0 && i + 1 < argc) {
            host = argv[++i];
        } else if (strcmp(argv[i], "--db") == 0 && i + 1 < argc) {
            db_path = argv[++i];
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            printUsage(argv[0]);
            return 1;
        }
    }

    if (demo_mode) {
        runDemo();
        return 0;
    }

    if (!dbIsAvailable()) {
        fprintf(stderr, "Error: %s\n", dbResultToString(DB_ERR_UNAVAILABLE));
        return 1;
    }

    MedMateApp app;
    DbResult init_res = appInit(&app, db_path, 64);
    if (init_res != DB_OK) {
        fprintf(stderr, "Failed to initialize MedMate app (%s): %s\n",
                dbResultToString(init_res), dbLastError(&app.db));
        return 1;
    }

    int rc = runHttpServer(&app, host, port);
    appFree(&app);
    return rc;
}
