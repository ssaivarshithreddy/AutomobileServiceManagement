# AutoCare — Automobile Service Centre Management

A lightweight, self-contained web application for managing automobile service centre records, built with a native C HTTP server (WinSock2) and a browser-based UI.

## Features

- **Service Visit Management**: Log, update, and delete vehicle service records with automatic total cost calculation (`parts_cost + labour_cost`), date validation (including leap years), and job status tracking (`In Progress`, `Completed`, `Delivered`).
- **Repeat Visits & Vehicle History**: Tracks multiple service visits per vehicle with unique `service_id` values, customer phone numbers, and regular returning customer detection.
- **KPI Dashboard & Views**:
  - **All Services**: Searchable table (by vehicle, customer, or phone) with C-backed QuickSort by cost (ascending or descending).
  - **Regular Customers**: Highlights returning vehicles and repeat service visits.
  - **High-Cost Filter**: Filter service visits above a configurable INR threshold with quick presets.
  - **Daily Summary**: Revenue, average bill, highest bill, and aggregate metrics.
- **Persistence & Export**:
  - Atomic binary storage in `service_records.dat` (v2 format `ACV2`, with automatic migration from legacy v1 records).
  - Manual **Save** and **Reload** controls, plus **Export CSV** for accounting backups.

## Project Structure

```text
Automobile Service Management/
├── service_web.exe       # Standalone Windows web server executable
├── web_server.c          # WinSock2 HTTP server & REST API handlers
├── service_core.c        # Core business logic, validation, QuickSort & binary I/O
├── service_core.h        # Data structures (VehicleService, ServiceStore) & declarations
├── service_records.dat   # Binary data file storing service records
└── web/
    ├── index.html        # Application UI
    ├── styles.css        # Styling
    ├── app.js            # Frontend logic & API integration
    └── favicon.svg       # App icon
```

## Running the Application

1. Run `service_web.exe` from the project root directory (so it can locate `web/` and `service_records.dat`):
   ```powershell
   .\service_web.exe
   ```
   Optionally pass a custom port (default is `8080`):
   ```powershell
   .\service_web.exe 9000
   ```
2. Open your browser and navigate to:
   ```text
   http://localhost:8080
   ```
   *(The server binds to `127.0.0.1`.)*

## Building from Source (Windows)

If you modify the C source files, recompile with MinGW-w64 (`gcc`) linking against WinSock2 (`-lws2_32`):

```powershell
gcc -O2 -Wall -Wextra -o service_web.exe web_server.c service_core.c -lws2_32
```

## REST API Endpoints

| Method | Endpoint | Description |
| :--- | :--- | :--- |
| `GET` | `/api/records` | List all service records |
| `POST` | `/api/records` | Create a new service visit |
| `PUT` | `/api/records` | Update an existing service record |
| `DELETE` | `/api/records` | Delete a service record |
| `GET` | `/api/records/search` | Search records |
| `POST` | `/api/records/sort` | Sort records by cost using QuickSort |
| `GET` | `/api/records/high-cost` | Filter records above a cost threshold |
| `GET` | `/api/summary` | Retrieve KPI & summary statistics |
| `GET` | `/api/customers/regular` | List regular/returning customers |
| `GET` | `/api/vehicles/history` | Retrieve service history for a vehicle |
| `GET` | `/api/export/csv` | Download all records as a CSV file |
| `POST` | `/api/storage/save` | Save in-memory records to `service_records.dat` |
| `POST` | `/api/storage/load` | Reload records from `service_records.dat` |
