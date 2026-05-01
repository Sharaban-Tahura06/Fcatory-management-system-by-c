/*
 * Factory Worker Information System (C, file + struct)
 * ----------------------------------------------------
 * Features
 *  - Admin login (default: username "admin", password "admin123")
 *  - Worker login using Worker ID + password
 *  - Store data with C structs in a binary file (workers.dat)
 *  - Add/Search/List/Update/Delete worker
 *  - Attendance + overtime + leave tracking
 *  - Salary slip calculation and export to a text file
 *  - Worker self-service: view profile, view salary slip, change password
 *
 *  Compile (GCC):  gcc -o factory main.c
 *  Run:            ./factory   (or factory.exe on Windows)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#ifdef _WIN32
#define CLEAR "cls"
#else
#define CLEAR "clear"
#endif

#define WORKER_FILE "workers.dat"
#define MAX_STR 64

/* ---------------------------
   Data structure definitions
   --------------------------- */

typedef struct {
    int id;                         // unique worker ID (login ID)
    char name[MAX_STR];
    int age;
    char contact[MAX_STR];
    char department[MAX_STR];
    char designation[MAX_STR];
    char shift[MAX_STR];

    float baseSalary;               // monthly base salary
    float overtimeRate;             // money per overtime hour

    // HR/attendance
    int attendanceDays;             // present days in current month
    int leaveDays;                  // unpaid leave days in current month
    float overtimeHours;            // total overtime hours in current month
    int performanceRating;          // 1..5

    char password[24];              // worker password (plain for simplicity)
} Worker;

/* ---------------------------
   Utility helpers
   --------------------------- */

void pressEnter(void) {
    printf("\nPress ENTER to continue...");
    int c; while ((c = getchar()) != '\n' && c != EOF) {}
}

void trimNewline(char *s) {
    size_t n = strlen(s);
    if (n && (s[n-1] == '\n' || s[n-1] == '\r')) s[n-1] = '\0';
}

void readLine(const char *prompt, char *out, size_t n) {
    printf("%s", prompt);
    if (fgets(out, (int)n, stdin) == NULL) { out[0] = '\0'; return; }
    trimNewline(out);
}

int readInt(const char *prompt, int minv, int maxv) {
    char buf[64];
    int x;
    while (1) {
        printf("%s", prompt);
        if (!fgets(buf, sizeof(buf), stdin)) continue;
        if (sscanf(buf, "%d", &x) == 1 && x >= minv && x <= maxv) return x;
        printf("Invalid input. Try again.\n");
    }
}

float readFloat(const char *prompt, float minv, float maxv) {
    char buf[64];
    float x;
    while (1) {
        printf("%s", prompt);
        if (!fgets(buf, sizeof(buf), stdin)) continue;
        if (sscanf(buf, "%f", &x) == 1 && x >= minv && x <= maxv) return x;
        printf("Invalid input. Try again.\n");
    }
}

/* ---------------------------
   File operations
   --------------------------- */

FILE* openWorkerFile(const char *mode) {
    FILE *fp = fopen(WORKER_FILE, mode);
    if (!fp) {
        // if reading failed because file doesn't exist, create it
        if (strcmp(mode, "rb+") == 0 || strcmp(mode, "ab+") == 0 || strcmp(mode, "rb") == 0) {
            fp = fopen(WORKER_FILE, "ab+");
            if (!fp) { perror("workers.dat"); exit(1); }
            fclose(fp);
            fp = fopen(WORKER_FILE, mode);
        }
    }
    if (!fp) { perror("workers.dat"); exit(1); }
    return fp;
}

int workerExists(int id) {
    FILE *fp = openWorkerFile("rb");
    Worker w; int found = 0;
    while (fread(&w, sizeof(Worker), 1, fp) == 1) {
        if (w.id == id) { found = 1; break; }
    }
    fclose(fp);
    return found;
}

int saveWorker(const Worker *w) { // append new
    FILE *fp = openWorkerFile("ab");
    int ok = fwrite(w, sizeof(Worker), 1, fp) == 1;
    fclose(fp);
    return ok;
}

int updateWorker(const Worker *w) { // rewrite matching id
    FILE *fp = openWorkerFile("rb+");
    Worker cur; long pos;
    while ((pos = ftell(fp)), fread(&cur, sizeof(Worker), 1, fp) == 1) {
        if (cur.id == w->id) {
            fseek(fp, pos, SEEK_SET);
            int ok = fwrite(w, sizeof(Worker), 1, fp) == 1;
            fclose(fp);
            return ok;
        }
    }
    fclose(fp);
    return 0;
}

int loadWorker(int id, Worker *out) {
    FILE *fp = openWorkerFile("rb");
    Worker w; int found = 0;
    while (fread(&w, sizeof(Worker), 1, fp) == 1) {
        if (w.id == id) { *out = w; found = 1; break; }
    }
    fclose(fp);
    return found;
}

int deleteWorker(int id) {
    FILE *in = openWorkerFile("rb");
    FILE *out = fopen("workers.tmp", "wb");
    if (!out) { perror("workers.tmp"); fclose(in); return 0; }
    Worker w; int removed = 0;
    while (fread(&w, sizeof(Worker), 1, in) == 1) {
        if (w.id == id) { removed = 1; continue; }
        fwrite(&w, sizeof(Worker), 1, out);
    }
    fclose(in); fclose(out);
    remove(WORKER_FILE);
    rename("workers.tmp", WORKER_FILE);
    return removed;
}

void listWorkers(void) {
    FILE *fp = openWorkerFile("rb");
    Worker w; int count = 0;
    printf("\n%-6s %-22s %-12s %-14s %-10s %-10s\n", "ID", "Name", "Department", "Designation", "Shift", "Rating");
    printf("--------------------------------------------------------------------------------\n");
    while (fread(&w, sizeof(Worker), 1, fp) == 1) {
        printf("%-6d %-22s %-12s %-14s %-10s %-10d\n", w.id, w.name, w.department, w.designation, w.shift, w.performanceRating);
        count++;
    }
    if (!count) printf("No workers found.\n");
    fclose(fp);
}

/* ---------------------------
   Salary logic
   --------------------------- */

typedef struct {
    float perDay;
    float overtimePay;
    float leaveDeduction;
    float gross;
} Salary;

Salary computeSalary(const Worker *w) {
    Salary s;
    int workingDays = 26; // assumption
    s.perDay = (workingDays > 0) ? (w->baseSalary / workingDays) : 0.0f;
    s.overtimePay = w->overtimeHours * w->overtimeRate;
    s.leaveDeduction = w->leaveDays * s.perDay;
    s.gross = w->baseSalary - s.leaveDeduction + s.overtimePay;
    return s;
}

void showSalarySlip(const Worker *w, int saveToFile) {
    Salary s = computeSalary(w);

    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    char datebuf[32];
    strftime(datebuf, sizeof(datebuf), "%Y-%m-%d", tm);

    printf("\n============== SALARY SLIP ==============\n");
    printf("Date: %s\n", datebuf);
    printf("Worker ID : %d\n", w->id);
    printf("Name      : %s\n", w->name);
    printf("Dept/Desg : %s / %s\n", w->department, w->designation);
    printf("Shift     : %s\n", w->shift);
    printf("----------------------------------------\n");
    printf("Base Salary        : %.2f\n", w->baseSalary);
    printf("Overtime Hours     : %.1f  x  Rate %.2f  =  %.2f\n", w->overtimeHours, w->overtimeRate, s.overtimePay);
    printf("Unpaid Leave Days  : %d  x  Per-day %.2f  =  -%.2f\n", w->leaveDays, s.perDay, s.leaveDeduction);
    printf("----------------------------------------\n");
    printf("GROSS PAY          : %.2f\n", s.gross);
    printf("========================================\n");

    if (saveToFile) {
        char fname[64];
        snprintf(fname, sizeof(fname), "salaryslip_%d.txt", w->id);
        FILE *fp = fopen(fname, "w");
        if (fp) {
            fprintf(fp,
                    "Salary Slip (%s)\nWorker ID: %d\nName: %s\nDept/Desg: %s/%s\nShift: %s\nBase: %.2f\nOvertime: %.2f (%.1f h x %.2f)\nUnpaid Leave: -%.2f (%d d x %.2f)\nGROSS: %.2f\n",
                    datebuf, w->id, w->name, w->department, w->designation, w->shift,
                    w->baseSalary, s.overtimePay, w->overtimeHours, w->overtimeRate,
                    s.leaveDeduction, w->leaveDays, s.perDay, s.gross);
            fclose(fp);
            printf("Saved to %s\n", fname);
        } else {
            printf("Could not write salary file.\n");
        }
    }
}

/* ---------------------------
   Admin functions
   --------------------------- */

void adminAddWorker(void) {
    Worker w = {0};
    printf("\n--- Add Worker ---\n");
    w.id = readInt("Worker ID (integer): ", 1, 1000000000);
    if (workerExists(w.id)) {
        printf("ID already exists.\n");
        return;
    }
    readLine("Name: ", w.name, sizeof(w.name));
    w.age = readInt("Age: ", 14, 80);
    readLine("Contact: ", w.contact, sizeof(w.contact));
    readLine("Department: ", w.department, sizeof(w.department));
    readLine("Designation: ", w.designation, sizeof(w.designation));
    readLine("Shift (e.g., Day/Night): ", w.shift, sizeof(w.shift));

    w.baseSalary = readFloat("Base Salary (monthly): ", 0, 100000000);
    w.overtimeRate = readFloat("Overtime Rate per hour: ", 0, 1000000);

    w.attendanceDays = readInt("Attendance days (this month): ", 0, 31);
    w.leaveDays = readInt("Unpaid leave days (this month): ", 0, 31);
    w.overtimeHours = readFloat("Overtime hours (this month): ", 0, 1000);
    w.performanceRating = readInt("Performance rating (1-5): ", 1, 5);

    readLine("Set worker password: ", w.password, sizeof(w.password));

    if (saveWorker(&w)) printf("Worker added successfully.\n");
    else printf("Failed to add worker.\n");
}

void adminSearchWorker(void) {
    int id = readInt("Enter Worker ID to search: ", 1, 1000000000);
    Worker w;
    if (!loadWorker(id, &w)) { printf("Worker not found.\n"); return; }
    printf("\n--- Worker Profile ---\n");
    printf("ID: %d\nName: %s\nAge: %d\nContact: %s\nDept: %s\nDesignation: %s\nShift: %s\nBase: %.2f\nOT Rate: %.2f\nAttendance: %d\nLeave: %d\nOT Hours: %.1f\nRating: %d\n",
           w.id, w.name, w.age, w.contact, w.department, w.designation, w.shift,
           w.baseSalary, w.overtimeRate, w.attendanceDays, w.leaveDays, w.overtimeHours, w.performanceRating);
}

void adminUpdateAttendance(void) {
    int id = readInt("Worker ID to update: ", 1, 1000000000);
    Worker w; if (!loadWorker(id, &w)) { printf("Worker not found.\n"); return; }
    printf("\nUpdating attendance & pay data for %s (ID %d)\n", w.name, w.id);
    w.attendanceDays = readInt("Attendance days: ", 0, 31);
    w.leaveDays = readInt("Unpaid leave days: ", 0, 31);
    w.overtimeHours = readFloat("Overtime hours: ", 0, 1000);
    w.baseSalary = readFloat("Base Salary (monthly): ", 0, 100000000);
    w.overtimeRate = readFloat("Overtime Rate per hour: ", 0, 1000000);
    w.performanceRating = readInt("Performance rating (1-5): ", 1, 5);

    if (updateWorker(&w)) printf("Updated successfully.\n");
    else printf("Update failed.\n");
}

void adminResetPassword(void) {
    int id = readInt("Worker ID to reset password: ", 1, 1000000000);
    Worker w; if (!loadWorker(id, &w)) { printf("Worker not found.\n"); return; }
    readLine("New password: ", w.password, sizeof(w.password));
    if (updateWorker(&w)) printf("Password updated.\n");
    else printf("Failed to update password.\n");
}

void adminDeleteWorker(void) {
    int id = readInt("Worker ID to delete: ", 1, 1000000000);
    if (deleteWorker(id)) printf("Worker deleted.\n");
    else printf("Worker not found.\n");
}

void adminGenerateSlip(void) {
    int id = readInt("Worker ID for salary slip: ", 1, 1000000000);
    Worker w; if (!loadWorker(id, &w)) { printf("Worker not found.\n"); return; }
    showSalarySlip(&w, 1);
}

/* ---------------------------
   Worker self-service
   --------------------------- */

int workerLogin(Worker *out) {
    int id = readInt("Worker ID: ", 1, 1000000000);
    char pass[32];
    readLine("Password: ", pass, sizeof(pass));
    Worker w;
    if (!loadWorker(id, &w)) { printf("Invalid ID or password.\n"); return 0; }
    if (strcmp(pass, w.password) != 0) { printf("Invalid ID or password.\n"); return 0; }
    *out = w;
    return 1;
}

void workerMenu(Worker *w) {
    int choice;
    do {
        printf("\n===== Worker Menu (ID %d: %s) =====\n", w->id, w->name);
        printf("1. View my profile\n");
        printf("2. View my salary slip\n");
        printf("3. Download salary slip to file\n");
        printf("4. Change my password\n");
        printf("0. Logout\n");
        choice = readInt("Choose: ", 0, 9);
        if (choice == 1) {
            printf("\n--- My Profile ---\n");
            printf("ID: %d\nName: %s\nAge: %d\nContact: %s\nDept: %s\nDesignation: %s\nShift: %s\nBase: %.2f\nOT Rate: %.2f\nAttendance: %d\nLeave: %d\nOT Hours: %.1f\nRating: %d\n",
                   w->id, w->name, w->age, w->contact, w->department, w->designation, w->shift,
                   w->baseSalary, w->overtimeRate, w->attendanceDays, w->leaveDays, w->overtimeHours, w->performanceRating);
        } else if (choice == 2) {
            showSalarySlip(w, 0);
        } else if (choice == 3) {
            showSalarySlip(w, 1);
        } else if (choice == 4) {
            char np[24];
            readLine("New password: ", np, sizeof(np));
            strncpy(w->password, np, sizeof(w->password));
            if (updateWorker(w)) printf("Password changed.\n");
            else printf("Failed to save password.\n");
        }
    } while (choice != 0);
}

/* ---------------------------
   Admin menu & login
   --------------------------- */

int adminLogin(void) {
    char user[32], pass[32];
    readLine("Admin username: ", user, sizeof(user));
    readLine("Admin password: ", pass, sizeof(pass));
    if (strcmp(user, "admin") == 0 && strcmp(pass, "admin123") == 0) return 1;
    printf("Wrong admin credentials.\n");
    return 0;
}

void adminMenu(void) {
    int choice;
    do {
        printf("\n=========== Admin Menu ===========\n");
        printf("1. Add worker\n");
        printf("2. List all workers\n");
        printf("3. Search worker\n");
        printf("4. Update attendance/salary/rating\n");
        printf("5. Generate salary slip (save file)\n");
        printf("6. Reset worker password\n");
        printf("7. Delete worker\n");
        printf("0. Logout\n");
        choice = readInt("Choose: ", 0, 9);
        switch (choice) {
            case 1: adminAddWorker(); break;
            case 2: listWorkers(); break;
            case 3: adminSearchWorker(); break;
            case 4: adminUpdateAttendance(); break;
            case 5: adminGenerateSlip(); break;
            case 6: adminResetPassword(); break;
            case 7: adminDeleteWorker(); break;
        }
        if (choice != 0) pressEnter();
        system(CLEAR);
    } while (choice != 0);
}

/* ---------------------------
   Main menu
   --------------------------- */

int main(void) {
    system(CLEAR);
    printf("==============================================\n");
    printf(" Factory Worker Information System (C)\n");
    printf(" File + Struct + Login + Salary Slip\n");
    printf("==============================================\n");

    int choice;
    while (1) {
        printf("\nMain Menu\n");
        printf("1. Admin login\n");
        printf("2. Worker login\n");
        printf("0. Exit\n");
        choice = readInt("Choose: ", 0, 2);
        system(CLEAR);
        if (choice == 1) {
            if (adminLogin()) { system(CLEAR); adminMenu(); }
            else { pressEnter(); system(CLEAR); }
        } else if (choice == 2) {
            Worker w;
            if (workerLogin(&w)) { system(CLEAR); workerMenu(&w); }
            else { pressEnter(); system(CLEAR); }
        } else if (choice == 0) {
            printf("Goodbye!\n");
            break;
        }
    }
    return 0;
}


