#ifndef SERVICE_CORE_H
#define SERVICE_CORE_H

#include <stdbool.h>

#define MAX_RECORDS 1000
#define STR_LEN 50
#define PHONE_LEN 20
#define STATUS_LEN 20
#define FILE_NAME "service_records.dat"
#define FILE_MAGIC_V2 0x32564341u /* "ACV2" */

typedef struct {
    int day;
    int month;
    int year;
} Date;

/* Legacy v1 structure for seamless migration from older service_records.dat */
typedef struct {
    char vehicle_number[20];
    char customer_name[STR_LEN];
    char vehicle_model[STR_LEN];
    char service_type[STR_LEN];
    Date service_date;
    double parts_cost;
    double labour_cost;
    double total_service_cost;
} LegacyVehicleService;

/* Production v2 structure: supports repeat visits, contact phone, and job status */
typedef struct {
    int service_id;
    char vehicle_number[20];
    char customer_name[STR_LEN];
    char customer_phone[PHONE_LEN];
    char vehicle_model[STR_LEN];
    char service_type[STR_LEN];
    char status[STATUS_LEN]; /* "In Progress", "Completed", "Delivered" */
    Date service_date;
    double parts_cost;
    double labour_cost;
    double total_service_cost;
} VehicleService;

/* Dynamic list container */
typedef struct {
    VehicleService *items;
    int count;
    int capacity;
    int next_id;
} ServiceStore;

void store_init(ServiceStore *store);
void store_free(ServiceStore *store);
bool store_ensure_capacity(ServiceStore *store, int min_cap);

/* Pointer-based cost & update operations */
void calculate_total_cost(VehicleService *record);
void update_service_record(VehicleService *record, const char *new_model,
                           const char *new_service_type, Date new_date,
                           double new_parts_cost, double new_labour_cost);

/* Validation & search utilities */
bool is_leap_year(int year);
bool is_valid_date(Date date);
bool is_valid_cost(double cost);
bool is_valid_status(const char *status);
void to_upper_str(char *str);
void trim_str(char *str);
int search_by_service_id(const VehicleService records[], int count, int service_id);
int search_vehicle_index(const VehicleService records[], int count, const char *vnum);
int count_vehicle_visits(const VehicleService records[], int count, const char *vnum);
bool has_duplicate_visit(const VehicleService records[], int count, const char *vnum,
                         Date date, const char *service_type, int exclude_id);

/* QuickSort algorithm */
int partition_records(VehicleService records[], int low, int high, bool ascending);
void quick_sort_records(VehicleService records[], int low, int high, bool ascending);

/* Atomic binary persistence (supports v2 + automatic v1 migration) */
int save_store_to_file(const ServiceStore *store, const char *filename);
int load_store_from_file(ServiceStore *store, const char *filename);

#endif /* SERVICE_CORE_H */
