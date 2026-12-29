# Online Examination and Result Processing System

A full-stack college project built with **C++17**, **SQLite**, **cpp-httplib**, **nlohmann/json**, **PicoSHA2**, and clean **HTML / CSS / plain JavaScript**.

---

## Live Preview (Full-Stack on Vercel)

- **Vercel URL:** https://exam-system-frontend-eta.vercel.app/
- Vercel runs both the static `frontend/` and the Serverless API (`api/index.js`) backed by PostgreSQL (`DATABASE_URL`).
- To enable the database on Vercel:
  1. Upload `api/index.js`, `package.json`, and `vercel.json` along with `frontend/` to your GitHub repo.
  2. In Vercel Dashboard → **Storage** → add a free **Neon** (or Supabase) Postgres database and connect it to the project (this automatically sets `DATABASE_URL` / `POSTGRES_URL`).
  3. Set Vercel **Root Directory** to `exam-system` (if the repo has an outer folder) and click **Redeploy**.
  4. On the first request, `api/index.js` automatically creates all tables, adds the default admin (`ADMIN001` / `Admin@123`), and seeds the 20 starter questions.
- *(Your original C++17 + SQLite server in `backend/` is untouched and still runs locally via `exam-server.exe`.)*

---

## Features

- **Student Authentication**: Register, login, logout, show/hide password toggle, salted SHA-256 hashing (demo-level security), random session tokens, and `autocomplete="off"` + form reset on page load so previous student details don't auto-fill.
- **Role-Based Access**: Students cannot access admin routes or another student's attempts/results.
- **Timed Exam**:
  - 10 random questions per exam (from GK, Aptitude, English, Basic C++).
  - 10-minute server-checked countdown timer (turns red in the last minute).
  - Auto-submit when timer hits zero.
  - Refresh-safe: same 10 questions, remaining timer, saved answers, and Mark for Review state persist in SQLite.
  - Correct answers are **never** sent to the browser before submission.
  - Double submission is blocked (`409 Conflict`).
- **Question Palette**: Grey (not visited), Red (not answered), Green (answered), Purple (marked for review). Responsive (moves below question on mobile).
- **Instant Results**:
  - Pass mark: **33% or more** (`>= 33.0`). No negative marking.
  - PASS: smooth animated green tick + confetti + `"You cooked! W result."`
  - FAIL: red cross + gentle drop-down animation + `"Not this time. Lock in and try again."`
  - Correct, wrong, skipped, time taken, subject-wise score bars, and full answer review.
- **Student Dashboard**: Welcome message, exam rules, best score card, past attempts table.
- **Admin Panel**:
  - Add, edit, and delete questions.
  - View all results, search by register number, sorted rank list (using `std::sort`).
  - Summary cards: total registered students, pass count, fail count.
  - Export rank list as CSV (saved via `std::ofstream` and downloaded in browser).

---

## Default Admin Login

- **Register Number:** `ADMIN001`
- **Password:** `Admin@123`

### How to Change the Default Admin Password (or Login ID)

Stop the server, then run from the `exam-system/` folder:

```powershell
# Change password only:
.\exam-server.exe --set-admin-password YourNewStrongPassword

# Change password and use a custom admin login ID:
.\exam-server.exe --set-admin-password YourNewStrongPassword --admin-reg ADMIN99
```

---

## How to Reset the Database

All users, sessions, questions, attempts, responses, and results are stored in `database/exam.db`.

1. Stop the running server (`Ctrl + C`).
2. Delete the database file:
   ```powershell
   Remove-Item database/exam.db
   ```
3. Start the server again:
   ```powershell
   .\exam-server.exe
   ```

The server automatically recreates `database/exam.db` from `database/schema.sql`, adds the default admin (`ADMIN001` / `Admin@123`), and re-seeds the 20 starter questions.

---

## Build & Run (Windows — MSYS2 UCRT64 / MinGW-W64)

Open a terminal inside the `exam-system/` folder and run:

```powershell
# 1. Compile SQLite (C file) with gcc
gcc -O2 -c backend/libs/sqlite3.c -o backend/sqlite3.o

# 2. Compile C++17 server with g++
g++ -std=c++17 -O2 -Ibackend -Ibackend/libs `
    backend/main.cpp backend/Database.cpp backend/Exam.cpp backend/Result.cpp backend/sqlite3.o `
    -o exam-server.exe -lws2_32 -pthread

# 3. Run the server
.\exam-server.exe
```

Then open **http://localhost:8080** in your browser.

*(Optional: On Linux / WSL, compile without `-lws2_32` and link `-lpthread -ldl`.)*

---

## What to Upload to GitHub

### Upload these files & folders
- `README.md`
- `.gitignore`
- `database/schema.sql`
- `backend/AppError.h`, `backend/Auth.h`, `backend/Database.h`, `backend/Database.cpp`, `backend/Exam.h`, `backend/Exam.cpp`, `backend/Result.h`, `backend/Result.cpp`, `backend/User.h`, `backend/main.cpp`
- `backend/libs/` (`httplib.h`, `json.hpp`, `picosha2.h`, `sqlite3.c`, `sqlite3.h`) — `sqlite3.c` is ~9.2 MB, well under GitHub's 100 MB limit.
- `frontend/` (all 7 `.html` files, `css/style.css`, and all 8 `.js` files)
- `tests/result_boundary_test.cpp`

### Do NOT upload (already listed in `.gitignore`)
- `exam-server.exe` (compiled Windows binary)
- `backend/sqlite3.o` (compiled object file)
- `tests/result_boundary_test.exe` (compiled test binary)
- `database/exam.db` (local test users/results — recreated automatically on run)
- `database/results_export.csv` (generated CSV output)

---

## C++ OOP & STL Concepts Used

| Concept | Where It Is Used |
|---|---|
| Classes & Objects | `Database`, `Exam`, `Result`, `User`, `Student`, `Admin`, `AppError` |
| Encapsulation | Private fields + public getters in `User` (`backend/User.h`) and `Result` (`backend/Result.h`) |
| Inheritance | `Student` and `Admin` inherit from `User` (`backend/User.h`) |
| Polymorphism | Virtual `homePage()` returns `/dashboard.html` or `/admin.html` (`backend/User.h`, `backend/main.cpp`) |
| Constructors & Destructors | `Database` opens/closes SQLite (`backend/Database.cpp`), `Result` computes score/status (`backend/Result.cpp`) |
| STL `vector` | Question lists, subject scores, result lists (`backend/Exam.cpp`, `backend/Database.cpp`) |
| STL `map` | Answer storage keyed by question ID (`backend/Exam.cpp`, `backend/main.cpp`) |
| STL `sort` | Rank list sorting (`backend/main.cpp` in `/api/admin/results`) |
| Exception Handling | `try / catch` with `AppError` (`backend/AppError.h`, `handleRoute` in `backend/main.cpp`) |
| File Handling | `std::ifstream` reads `schema.sql`, `std::ofstream` exports `database/results_export.csv` |

---

## Security Note

This project uses **demo-level security** suitable for a college mini-project:
- Passwords are hashed with salted SHA-256 (PicoSHA2) — never stored in plain text.
- All SQL queries with user input use SQLite prepared statements.
- Frontend JS uses `textContent` / `createElement` instead of `innerHTML` for user text.
- Production websites should use HTTPS, slower password hashing (like Argon2/bcrypt), CSRF tokens, and rate limiting.

---

## Tests

Run the 33% boundary unit test:

```powershell
g++ -std=c++17 -Ibackend tests/result_boundary_test.cpp backend/Result.cpp -o tests/result_boundary_test.exe
.\tests\result_boundary_test.exe
```

Verified with:
- C++ unit test: `3/10 FAIL`, `4/10 PASS`, `32% FAIL`, `33% PASS`.
- Live HTTP API tests: register, duplicate `409`, wrong password `401`, polymorphic redirects, student blocked from admin `403`, 10-question paper without leaking answers, save/refresh/resume, submit + double-submit `409`, admin question CRUD, rank list, and CSV export.
