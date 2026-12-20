#ifndef MEDMATE_EXPIRY_H
#define MEDMATE_EXPIRY_H

#include <stdbool.h>
#include <stddef.h>

#define DATE_STR_MAX 11       /* "YYYY-MM-DD" + '\0' */
#define DATETIME_STR_MAX 17   /* "YYYY-MM-DD HH:MM" + '\0' */
#define DEFAULT_NEAR_EXPIRY_DAYS 7

typedef struct Date {
    int year;
    int month;
    int day;
} Date;

typedef struct DateTime {
    int year;
    int month;
    int day;
    int hour;
    int minute;
} DateTime;

typedef enum ExpiryStatus {
    EXPIRY_VALID = 0,
    EXPIRY_NEAR_EXPIRY = 1,
    EXPIRY_EXPIRED = 2,
    EXPIRY_INVALID = -1
} ExpiryStatus;

/* Forward declaration to avoid circular header dependency. */
struct MedicineList;

/* Calendar helpers (strict Gregorian rules including leap years). */
bool isLeapYear(int year);
int daysInMonth(int year, int month);

/* Strict format parsing and validation:
 *   Date:     "YYYY-MM-DD"
 *   DateTime: "YYYY-MM-DD HH:MM" (24-hour clock)
 */
bool parseDate(const char *date_str, Date *out_date);
bool parseDateTime(const char *date_time_str, DateTime *out_dt);
bool isValidExpiryDate(const char *date_str);
bool isValidDateTime(const char *date_time_str);

/* Comparison functions return -1 if a < b, 0 if a == b, 1 if a > b. */
int compareDates(const Date *a, const Date *b);
int compareDateTimes(const DateTime *a, const DateTime *b);
int compareDateStrings(const char *a, const char *b);
int compareDateTimeStrings(const char *a, const char *b);

/* Exact day/minute differences using proleptic Gregorian day numbers.
 * Returns true on success; *out_days / *out_minutes = to - from.
 */
long long dateToDays(const Date *date);
bool daysBetweenDates(const char *from_date, const char *to_date, int *out_days);
bool minutesBetweenDateTimes(const char *from_dt, const char *to_dt, long long *out_minutes);

/* System local clock formatting. */
bool getCurrentDate(char *out_buf, size_t buf_size);
bool getCurrentDateTime(char *out_buf, size_t buf_size);

/* Expiry classification relative to reference_date ("YYYY-MM-DD"). */
ExpiryStatus classifyExpiry(const char *expiry_date,
                            const char *reference_date,
                            int near_expiry_threshold_days);
const char *expiryStatusToString(ExpiryStatus status);

/* Reporting helpers over a MedicineList. */
void countByExpiryStatus(const struct MedicineList *list,
                         const char *reference_date,
                         int near_expiry_threshold_days,
                         size_t *out_valid,
                         size_t *out_near_expiry,
                         size_t *out_expired);
void displayExpiryReport(const struct MedicineList *list,
                         const char *reference_date,
                         int near_expiry_threshold_days);

#endif /* MEDMATE_EXPIRY_H */
