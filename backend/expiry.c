#include "expiry.h"
#include "linked_list.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static bool parseDigits(const char *str, size_t start, size_t count, int *out_val) {
    int value = 0;
    for (size_t i = 0; i < count; i++) {
        unsigned char ch = (unsigned char)str[start + i];
        if (!isdigit(ch)) {
            return false;
        }
        value = value * 10 + (ch - '0');
    }
    *out_val = value;
    return true;
}

bool isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int daysInMonth(int year, int month) {
    static const int month_days[12] = {
        31, 28, 31, 30, 31, 30,
        31, 31, 30, 31, 30, 31
    };

    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return month_days[month - 1];
}

bool parseDate(const char *date_str, Date *out_date) {
    if (date_str == NULL || strlen(date_str) != 10) {
        return false;
    }
    if (date_str[4] != '-' || date_str[7] != '-') {
        return false;
    }

    int year = 0, month = 0, day = 0;
    if (!parseDigits(date_str, 0, 4, &year) ||
        !parseDigits(date_str, 5, 2, &month) ||
        !parseDigits(date_str, 8, 2, &day)) {
        return false;
    }

    if (year < 1900 || year > 9999) {
        return false;
    }
    int max_day = daysInMonth(year, month);
    if (max_day == 0 || day < 1 || day > max_day) {
        return false;
    }

    if (out_date != NULL) {
        out_date->year = year;
        out_date->month = month;
        out_date->day = day;
    }
    return true;
}

bool parseDateTime(const char *date_time_str, DateTime *out_dt) {
    if (date_time_str == NULL || strlen(date_time_str) != 16) {
        return false;
    }
    if (date_time_str[10] != ' ' || date_time_str[13] != ':') {
        return false;
    }

    char date_part[DATE_STR_MAX];
    memcpy(date_part, date_time_str, 10);
    date_part[10] = '\0';

    Date d;
    if (!parseDate(date_part, &d)) {
        return false;
    }

    int hour = 0, minute = 0;
    if (!parseDigits(date_time_str, 11, 2, &hour) ||
        !parseDigits(date_time_str, 14, 2, &minute)) {
        return false;
    }

    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
        return false;
    }

    if (out_dt != NULL) {
        out_dt->year = d.year;
        out_dt->month = d.month;
        out_dt->day = d.day;
        out_dt->hour = hour;
        out_dt->minute = minute;
    }
    return true;
}

bool isValidExpiryDate(const char *date_str) {
    return parseDate(date_str, NULL);
}

bool isValidDateTime(const char *date_time_str) {
    return parseDateTime(date_time_str, NULL);
}

int compareDates(const Date *a, const Date *b) {
    if (a->year != b->year) {
        return (a->year < b->year) ? -1 : 1;
    }
    if (a->month != b->month) {
        return (a->month < b->month) ? -1 : 1;
    }
    if (a->day != b->day) {
        return (a->day < b->day) ? -1 : 1;
    }
    return 0;
}

int compareDateTimes(const DateTime *a, const DateTime *b) {
    Date da = {a->year, a->month, a->day};
    Date db = {b->year, b->month, b->day};
    int date_cmp = compareDates(&da, &db);
    if (date_cmp != 0) {
        return date_cmp;
    }
    if (a->hour != b->hour) {
        return (a->hour < b->hour) ? -1 : 1;
    }
    if (a->minute != b->minute) {
        return (a->minute < b->minute) ? -1 : 1;
    }
    return 0;
}

int compareDateStrings(const char *a, const char *b) {
    Date da, db;
    bool va = parseDate(a, &da);
    bool vb = parseDate(b, &db);
    if (va && vb) {
        return compareDates(&da, &db);
    }
    if (!va && !vb) {
        return 0;
    }
    return va ? -1 : 1;
}

int compareDateTimeStrings(const char *a, const char *b) {
    DateTime dta, dtb;
    bool va = parseDateTime(a, &dta);
    bool vb = parseDateTime(b, &dtb);
    if (va && vb) {
        return compareDateTimes(&dta, &dtb);
    }
    if (!va && !vb) {
        return 0;
    }
    return va ? -1 : 1;
}

/* Howard Hinnant's civil-to-days algorithm (exact for proleptic Gregorian calendar). */
long long dateToDays(const Date *date) {
    long long y = date->year;
    unsigned m = (unsigned)date->month;
    unsigned d = (unsigned)date->day;

    y -= (m <= 2);
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (m + (m > 2 ? (unsigned)-3 : 9u)) + 2u) / 5u + d - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097LL + (long long)doe - 719468LL;
}

bool daysBetweenDates(const char *from_date, const char *to_date, int *out_days) {
    if (out_days == NULL) {
        return false;
    }
    Date from_d, to_d;
    if (!parseDate(from_date, &from_d) || !parseDate(to_date, &to_d)) {
        return false;
    }
    long long diff = dateToDays(&to_d) - dateToDays(&from_d);
    *out_days = (int)diff;
    return true;
}

bool minutesBetweenDateTimes(const char *from_dt, const char *to_dt, long long *out_minutes) {
    if (out_minutes == NULL) {
        return false;
    }
    DateTime from_t, to_t;
    if (!parseDateTime(from_dt, &from_t) || !parseDateTime(to_dt, &to_t)) {
        return false;
    }
    Date from_d = {from_t.year, from_t.month, from_t.day};
    Date to_d = {to_t.year, to_t.month, to_t.day};

    long long from_total = dateToDays(&from_d) * 1440LL + (long long)from_t.hour * 60LL + from_t.minute;
    long long to_total = dateToDays(&to_d) * 1440LL + (long long)to_t.hour * 60LL + to_t.minute;
    *out_minutes = to_total - from_total;
    return true;
}

bool getCurrentDate(char *out_buf, size_t buf_size) {
    if (out_buf == NULL || buf_size < DATE_STR_MAX) {
        return false;
    }
    time_t now = time(NULL);
    if (now == (time_t)-1) {
        return false;
    }
    struct tm *local = localtime(&now);
    if (local == NULL) {
        return false;
    }
    int written = snprintf(out_buf, buf_size, "%04d-%02d-%02d",
                           local->tm_year + 1900,
                           local->tm_mon + 1,
                           local->tm_mday);
    return written == 10;
}

bool getCurrentDateTime(char *out_buf, size_t buf_size) {
    if (out_buf == NULL || buf_size < DATETIME_STR_MAX) {
        return false;
    }
    time_t now = time(NULL);
    if (now == (time_t)-1) {
        return false;
    }
    struct tm *local = localtime(&now);
    if (local == NULL) {
        return false;
    }
    int written = snprintf(out_buf, buf_size, "%04d-%02d-%02d %02d:%02d",
                           local->tm_year + 1900,
                           local->tm_mon + 1,
                           local->tm_mday,
                           local->tm_hour,
                           local->tm_min);
    return written == 16;
}

ExpiryStatus classifyExpiry(const char *expiry_date,
                            const char *reference_date,
                            int near_expiry_threshold_days) {
    if (near_expiry_threshold_days < 0) {
        return EXPIRY_INVALID;
    }
    int days_remaining = 0;
    if (!daysBetweenDates(reference_date, expiry_date, &days_remaining)) {
        return EXPIRY_INVALID;
    }
    if (days_remaining < 0) {
        return EXPIRY_EXPIRED;
    }
    if (days_remaining <= near_expiry_threshold_days) {
        return EXPIRY_NEAR_EXPIRY;
    }
    return EXPIRY_VALID;
}

const char *expiryStatusToString(ExpiryStatus status) {
    switch (status) {
        case EXPIRY_VALID:
            return "Valid";
        case EXPIRY_NEAR_EXPIRY:
            return "Near Expiry";
        case EXPIRY_EXPIRED:
            return "Expired";
        case EXPIRY_INVALID:
        default:
            return "Invalid";
    }
}

void countByExpiryStatus(const struct MedicineList *list,
                         const char *reference_date,
                         int near_expiry_threshold_days,
                         size_t *out_valid,
                         size_t *out_near_expiry,
                         size_t *out_expired) {
    size_t valid = 0, near_exp = 0, expired = 0;

    if (list != NULL) {
        const Medicine *curr = list->head;
        while (curr != NULL) {
            ExpiryStatus status = classifyExpiry(curr->expiry_date,
                                                 reference_date,
                                                 near_expiry_threshold_days);
            if (status == EXPIRY_VALID) {
                valid++;
            } else if (status == EXPIRY_NEAR_EXPIRY) {
                near_exp++;
            } else if (status == EXPIRY_EXPIRED) {
                expired++;
            }
            curr = curr->next;
        }
    }

    if (out_valid != NULL) {
        *out_valid = valid;
    }
    if (out_near_expiry != NULL) {
        *out_near_expiry = near_exp;
    }
    if (out_expired != NULL) {
        *out_expired = expired;
    }
}

void displayExpiryReport(const struct MedicineList *list,
                         const char *reference_date,
                         int near_expiry_threshold_days) {
    printf("=== MedMate Expiry Report (Reference: %s, Threshold: %d days) ===\n",
           reference_date ? reference_date : "N/A",
           near_expiry_threshold_days);

    if (list == NULL || list->head == NULL) {
        printf("No medicines available.\n");
        return;
    }
    if (!isValidExpiryDate(reference_date) || near_expiry_threshold_days < 0) {
        printf("Invalid reference date or near-expiry threshold.\n");
        return;
    }

    printf("%-5s | %-22s | %-10s | %-6s | %-11s\n",
           "ID", "Medicine Name", "Expiry", "Days", "Status");
    printf("------+------------------------+------------+--------+------------\n");

    const Medicine *curr = list->head;
    while (curr != NULL) {
        int days_left = 0;
        daysBetweenDates(reference_date, curr->expiry_date, &days_left);
        ExpiryStatus status = classifyExpiry(curr->expiry_date,
                                             reference_date,
                                             near_expiry_threshold_days);
        printf("%-5d | %-22.22s | %-10s | %6d | %-11s\n",
               curr->medicine_id,
               curr->medicine_name,
               curr->expiry_date,
               days_left,
               expiryStatusToString(status));
        curr = curr->next;
    }

    size_t valid = 0, near_exp = 0, expired = 0;
    countByExpiryStatus(list, reference_date, near_expiry_threshold_days,
                        &valid, &near_exp, &expired);
    printf("Summary: %lu Valid, %lu Near Expiry, %lu Expired\n",
           (unsigned long)valid,
           (unsigned long)near_exp,
           (unsigned long)expired);
}
