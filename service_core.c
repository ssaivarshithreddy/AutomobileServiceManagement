#include "service_core.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void store_init(ServiceStore *store) {
    store->items = NULL;
    store->count = 0;
    store->capacity = 0;
    store->next_id = 1001;
    store_ensure_capacity(store, 64);
}

void store_free(ServiceStore *store) {
    free(store->items);
    store->items = NULL;
    store->count = 0;
    store->capacity = 0;
    store->next_id = 1001;
}

bool store_ensure_capacity(ServiceStore *store, int min_cap) {
    if (store->capacity >= min_cap) {
        return true;
    }
    int new_cap = store->capacity > 0 ? store->capacity : 64;
    while (new_cap < min_cap) {
        new_cap *= 2;
    }
    VehicleService *grown = (VehicleService *)realloc(store->items, (size_t)new_cap * sizeof(VehicleService));
    if (grown == NULL) {
        return false;
    }
    store->items = grown;
    store->capacity = new_cap;
    return true;
}

void calculate_total_cost(VehicleService *record) {
    if (record != NULL) {
        record->total_service_cost = record->parts_cost + record->labour_cost;
    }
}

void update_service_record(VehicleService *record, const char *new_model,
                           const char *new_service_type, Date new_date,
                           double new_parts_cost, double new_labour_cost) {
    if (record == NULL) {
        return;
    }

    if (new_model != NULL && strlen(new_model) > 0) {
        snprintf(record->vehicle_model, sizeof(record->vehicle_model), "%s", new_model);
    }
    if (new_service_type != NULL && strlen(new_service_type) > 0) {
        snprintf(record->service_type, sizeof(record->service_type), "%s", new_service_type);
    }
    record->service_date = new_date;
    record->parts_cost = new_parts_cost;
    record->labour_cost = new_labour_cost;

    calculate_total_cost(record);
}

bool is_leap_year(int year) {
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

bool is_valid_date(Date date) {
    if (date.year < 2000 || date.year > 2100) {
        return false;
    }
    if (date.month < 1 || date.month > 12) {
        return false;
    }

    int days_in_month[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (date.month == 2 && is_leap_year(date.year)) {
        days_in_month[2] = 29;
    }

    return (date.day >= 1 && date.day <= days_in_month[date.month]);
}

bool is_valid_cost(double cost) {
    return !isnan(cost) && !isinf(cost) && cost >= 0.0 && cost <= 100000000.0;
}

bool is_valid_status(const char *status) {
    if (status == NULL) {
        return false;
    }
    return strcmp(status, "In Progress") == 0 ||
           strcmp(status, "Completed") == 0 ||
           strcmp(status, "Delivered") == 0;
}

void to_upper_str(char *str) {
    if (str == NULL) {
        return;
    }
    for (int i = 0; str[i]; i++) {
        str[i] = (char)toupper((unsigned char)str[i]);
    }
}

void trim_str(char *str) {
    if (str == NULL) {
        return;
    }
    size_t len = strlen(str);
    while (len > 0 && isspace((unsigned char)str[len - 1])) {
        str[--len] = '\0';
    }
    size_t start = 0;
    while (str[start] != '\0' && isspace((unsigned char)str[start])) {
        start++;
    }
    if (start > 0) {
        memmove(str, str + start, len - start + 1);
    }
}

int search_by_service_id(const VehicleService records[], int count, int service_id) {
    for (int i = 0; i < count; i++) {
        if (records[i].service_id == service_id) {
            return i;
        }
    }
    return -1;
}

int search_vehicle_index(const VehicleService records[], int count, const char *vnum) {
    if (vnum == NULL) {
        return -1;
    }
    char target[20];
    snprintf(target, sizeof(target), "%s", vnum);
    trim_str(target);
    to_upper_str(target);

    if (strlen(target) == 0) {
        return -1;
    }

    for (int i = 0; i < count; i++) {
        char current[20];
        snprintf(current, sizeof(current), "%s", records[i].vehicle_number);
        to_upper_str(current);
        if (strcmp(current, target) == 0) {
            return i;
        }
    }
    return -1;
}

int count_vehicle_visits(const VehicleService records[], int count, const char *vnum) {
    if (vnum == NULL) {
        return 0;
    }
    char target[20];
    snprintf(target, sizeof(target), "%s", vnum);
    trim_str(target);
    to_upper_str(target);

    int visits = 0;
    for (int i = 0; i < count; i++) {
        char current[20];
        snprintf(current, sizeof(current), "%s", records[i].vehicle_number);
        to_upper_str(current);
        if (strcmp(current, target) == 0) {
            visits++;
        }
    }
    return visits;
}

bool has_duplicate_visit(const VehicleService records[], int count, const char *vnum,
                         Date date, const char *service_type, int exclude_id) {
    char target_v[20], target_s[STR_LEN];
    snprintf(target_v, sizeof(target_v), "%s", vnum);
    trim_str(target_v);
    to_upper_str(target_v);

    snprintf(target_s, sizeof(target_s), "%s", service_type);
    trim_str(target_s);
    to_upper_str(target_s);

    for (int i = 0; i < count; i++) {
        if (exclude_id > 0 && records[i].service_id == exclude_id) {
            continue;
        }
        char cur_v[20], cur_s[STR_LEN];
        snprintf(cur_v, sizeof(cur_v), "%s", records[i].vehicle_number);
        to_upper_str(cur_v);

        snprintf(cur_s, sizeof(cur_s), "%s", records[i].service_type);
        trim_str(cur_s);
        to_upper_str(cur_s);

        if (strcmp(cur_v, target_v) == 0 &&
            records[i].service_date.day == date.day &&
            records[i].service_date.month == date.month &&
            records[i].service_date.year == date.year &&
            strcmp(cur_s, target_s) == 0) {
            return true;
        }
    }
    return false;
}

int partition_records(VehicleService records[], int low, int high, bool ascending) {
    double pivot = records[high].total_service_cost;
    int i = low - 1;

    for (int j = low; j < high; j++) {
        bool should_swap = ascending
            ? (records[j].total_service_cost < pivot)
            : (records[j].total_service_cost > pivot);
        if (should_swap) {
            i++;
            VehicleService temp = records[i];
            records[i] = records[j];
            records[j] = temp;
        }
    }
    VehicleService temp = records[i + 1];
    records[i + 1] = records[high];
    records[high] = temp;
    return i + 1;
}

void quick_sort_records(VehicleService records[], int low, int high, bool ascending) {
    if (low < high) {
        int pi = partition_records(records, low, high, ascending);
        quick_sort_records(records, low, pi - 1, ascending);
        quick_sort_records(records, pi + 1, high, ascending);
    }
}

int save_store_to_file(const ServiceStore *store, const char *filename) {
    char tmp_name[300];
    snprintf(tmp_name, sizeof(tmp_name), "%s.tmp", filename);

    FILE *fp = fopen(tmp_name, "wb");
    if (fp == NULL) {
        return 0;
    }

    unsigned int magic = FILE_MAGIC_V2;
    if (fwrite(&magic, sizeof(unsigned int), 1, fp) != 1 ||
        fwrite(&store->next_id, sizeof(int), 1, fp) != 1 ||
        fwrite(&store->count, sizeof(int), 1, fp) != 1) {
        fclose(fp);
        remove(tmp_name);
        return 0;
    }

    if (store->count > 0) {
        size_t written = fwrite(store->items, sizeof(VehicleService), (size_t)store->count, fp);
        if (written != (size_t)store->count) {
            fclose(fp);
            remove(tmp_name);
            return 0;
        }
    }

    if (fflush(fp) != 0 || fclose(fp) != 0) {
        remove(tmp_name);
        return 0;
    }

    remove(filename);
    if (rename(tmp_name, filename) != 0) {
        return 0;
    }
    return 1;
}

int load_store_from_file(ServiceStore *store, const char *filename) {
    FILE *fp = fopen(filename, "rb");
    if (fp == NULL) {
        store->count = 0;
        store->next_id = 1001;
        return 0;
    }

    unsigned int first_word = 0;
    if (fread(&first_word, sizeof(unsigned int), 1, fp) != 1) {
        fclose(fp);
        store->count = 0;
        return -1;
    }

    if (first_word == FILE_MAGIC_V2) {
        int next_id = 1001;
        int file_count = 0;
        if (fread(&next_id, sizeof(int), 1, fp) != 1 ||
            fread(&file_count, sizeof(int), 1, fp) != 1 ||
            file_count < 0) {
            fclose(fp);
            store->count = 0;
            return -1;
        }

        if (!store_ensure_capacity(store, file_count + 16)) {
            fclose(fp);
            return -1;
        }

        size_t read_cnt = 0;
        if (file_count > 0) {
            read_cnt = fread(store->items, sizeof(VehicleService), (size_t)file_count, fp);
        }
        fclose(fp);

        store->count = (int)read_cnt;
        store->next_id = next_id > 1000 ? next_id : 1001;
        return 1;
    }

    /* Legacy v1 migration path: first_word is int file_count */
    int legacy_count = (int)first_word;
    if (legacy_count < 0 || legacy_count > 10000) {
        fclose(fp);
        store->count = 0;
        return -1;
    }

    if (!store_ensure_capacity(store, legacy_count + 16)) {
        fclose(fp);
        return -1;
    }

    store->count = 0;
    store->next_id = 1001;
    for (int i = 0; i < legacy_count; i++) {
        LegacyVehicleService leg;
        if (fread(&leg, sizeof(LegacyVehicleService), 1, fp) != 1) {
            break;
        }
        VehicleService v2;
        memset(&v2, 0, sizeof(v2));
        v2.service_id = store->next_id++;
        snprintf(v2.vehicle_number, sizeof(v2.vehicle_number), "%s", leg.vehicle_number);
        snprintf(v2.customer_name, sizeof(v2.customer_name), "%s", leg.customer_name);
        v2.customer_phone[0] = '\0';
        snprintf(v2.vehicle_model, sizeof(v2.vehicle_model), "%s", leg.vehicle_model);
        snprintf(v2.service_type, sizeof(v2.service_type), "%s", leg.service_type);
        snprintf(v2.status, sizeof(v2.status), "%s", "Completed");
        v2.service_date = leg.service_date;
        v2.parts_cost = leg.parts_cost;
        v2.labour_cost = leg.labour_cost;
        calculate_total_cost(&v2);
        store->items[store->count++] = v2;
    }
    fclose(fp);

    /* Atomically persist migrated v2 format */
    save_store_to_file(store, filename);
    return 1;
}
