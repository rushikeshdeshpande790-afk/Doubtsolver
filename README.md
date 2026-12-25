# Coding Contest Leaderboard (C++17 + Data Structures)

A full-stack **Coding Contest Leaderboard** built for a 2nd-year engineering Data Structures course using **C++17** (custom Hash Table, custom Max-Heap, custom SHA-256) and **plain HTML/CSS/vanilla JavaScript**. No database and no frontend or backend frameworks.

> **Security & Learning Disclaimer:** This is a learning project running on plain **HTTP** with iterated SHA-256 password hashing. A real production system must use **HTTPS (TLS)** and a memory-hard password hash such as **bcrypt** or **Argon2**.

---

## 1. Required Third-Party Headers

Before compiling the server, download these two single-header C++ libraries into `src/third_party/`:

1. **cpp-httplib (`httplib.h`)**
   - GitHub: https://github.com/yhirose/cpp-httplib
   - Direct download: https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h
   - Save to: `src/third_party/httplib.h`

2. **nlohmann/json (`json.hpp`)**
   - GitHub Releases: https://github.com/nlohmann/json/releases
   - Direct download: https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp
   - Save to: `src/third_party/json.hpp`

Quick download commands:
```bash
curl -L -o src/third_party/httplib.h https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h
curl -L -o src/third_party/json.hpp https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp
```

---

## 2. Build and Run

### Using Makefile
**Linux / macOS:**
```bash
make
./leaderboard
```

**Windows (MinGW):**
```bash
mingw32-make
leaderboard.exe
```

### Plain `g++` Commands
**Linux:**
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Isrc src/main.cpp -o leaderboard -pthread
./leaderboard
```

**Windows (MinGW):**
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Isrc src/main.cpp -o leaderboard.exe -lws2_32
leaderboard.exe
```

### Run Unit Tests (no third-party headers needed)
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Isrc tests.cpp -o tests
./tests
```

Open in your browser: **http://localhost:8080**

---

## 3. Demo Logins

- **Admin (First Run):** If no admin exists in `data/users.json`, the server automatically creates user `admin` with a **random password** and prints it **once** in the terminal console. Log in with that password and change it if needed.
- **Sample Participants** (all use password `Pass1234`):
  - `aarav_sharma` (4 solved)
  - `priya_patel` (4 solved)
  - `rohan_verma` (3 solved)
  - `ananya_iyer` (3 solved)
  - `kabir_khan` (2 solved — tied with `meera_nair`, broken alphabetically!)
  - `meera_nair` (2 solved)
  - `vikram_joshi` (1 solved)
  - `sneha_desai` (0 solved, 1 WA)

---

## 4. `curl` API Examples

**Login and save token:**
```bash
curl -s -X POST http://localhost:8080/api/login \
  -H "Content-Type: application/json" \
  -d '{"username":"aarav_sharma","password":"Pass1234"}'
```

**Authenticated call (Top 5 Leaderboard):**
```bash
curl -s http://localhost:8080/api/leaderboard?k=5 \
  -H "Authorization: Bearer <YOUR_TOKEN>"
```

---

## 5. How It Works (Real-World Analogy)

Think of running a college coding contest in an auditorium:

- **Hash Table = The Roll-Number Register:** When a student walks up to the desk and gives their username (`aarav_sharma`), the volunteer doesn't flip through every page of a notebook. They jump straight to the exact slot using the hash function in **O(1)** time. We reuse our `HashTable` for users, active sessions, problems, and participants.
- **Max-Heap = The Live Toppers Board:** Whenever a student solves a problem, their score changes. Instead of re-sorting all 500 students from scratch (`O(N log N)`), we know their exact slot on the board (`heapIndex`) and bubble them up or down (`siftUp` / `siftDown`) in **O(log N)** time! To show the Top K winners, we copy the board and pop K times (`O(N + K log N)`) without disturbing the real board.

---

## 6. Architecture & Flow Diagrams

### System Architecture
```
+-------------------+        HTTP + JSON (/api/*)        +--------------------------+
|  Browser (HTML /  | <--------------------------------> |  C++17 Server (httplib)  |
|  CSS / Vanilla JS)|     Static files (/public/*)       |  + std::mutex lock_guard |
+-------------------+                                    +------------+-------------+
                                                                      |
                         +--------------------+-----------------------+-------------------+
                         |                    |                       |                   |
                         v                    v                       v                   v
                 +---------------+    +---------------+      +----------------+   +--------------+
                 |  UserTable    |    | SessionTable  |      | ProblemTable   |   | Participant  |
                 |  HashTable    |    | HashTable     |      | HashTable      |   | Table (Hash) |
                 +---------------+    +---------------+      +----------------+   +------+-------+
                                                                                         |
                                                                      heapIndex sync     v
                 +---------------+                                                +--------------+
                 | JSON Storage  | <---- safe .tmp + rename --------------------> |   MaxHeap    |
                 | data/*.json   |                                                | (Top K Rank) |
                 +---------------+                                                +--------------+
```

### Login-to-Dashboard Flow
```
User                Browser (login.html)              C++ Server (/api/login)
 |                           |                                  |
 |-- Enter creds & Submit -->|                                  |
 |                           |-- POST /api/login -------------->|
 |                           |                                  |-- HashTable.find(key) O(1)
 |                           |                                  |-- 1000x SHA-256 + constantTimeEquals
 |                           |                                  |-- Generate 32-hex token -> SessionTable
 |                           |<-- 200 {token, role, ...} -------|
 |                           |-- Save token in sessionStorage   |
 |                           |-- Redirect by role:              |
 |                           |     admin -> /admin.html         |
 |                           |     participant -> /dashboard.html
 |                           |                                  |
 |                           |-- GET /api/me (Bearer token) --->|-- Validate token & role
 |<-- Render Dashboard ------|<-- 200 {username, role} ---------|
```

---

## 7. Viva Cheat Sheet (15 Questions & Answers)

1. **Why did you implement your own Hash Table instead of `std::unordered_map`?**
   To demonstrate mastery of hashing (djb2), collision handling via separate chaining, load-factor resizing at `0.75`, and collision counting for DS insights.
2. **Why did you implement your own Max-Heap instead of `std::priority_queue`?**
   `std::priority_queue` does not support updating a participant's score in place. Our `MaxHeap` tracks `heapIndex` on every swap so `updateKey` runs in `O(log N)`.
3. **Why not just sort the participant list on every leaderboard request?**
   Sorting takes `O(N log N)` every time. With a Max-Heap, score updates are `O(log N)` and fetching Top K is `O(N + K log N)`, which is much faster when `K << N`.
4. **What is the time complexity of `HashTable::find` and `insert`?**
   `O(1)` average case, `O(N)` worst case (if all keys collide or during a resize).
5. **What happens when the Hash Table load factor exceeds `0.75`?**
   `resize()` doubles the bucket array and rehashes all existing nodes, keeping chains short.
6. **How does `getTopK(k)` work without destroying the live leaderboard?**
   It copies the internal pointer vector (`O(N)`) into a temporary non-tracking heap and calls `extractMax()` `k` times (`O(K log N)`), leaving the original heap and `heapIndex` values untouched.
7. **How are ties broken on the leaderboard?**
   In one single comparator (`isBetterParticipant`): (1) more problems solved, (2) less total penalty, (3) earlier last-accepted time, (4) alphabetical username A-Z.
8. **How are passwords stored securely?**
   Never in plain text. Each user gets a random 16-byte salt, and we compute SHA-256 of `(salt + password)` repeated 1000 times, compared in constant time.
9. **Why do we use a random salt per user?**
   So two users with the same password get completely different hashes, defeating precomputed rainbow tables.
10. **Why is `std::mutex` (`std::lock_guard`) required?**
    `cpp-httplib` handles requests on multiple threads concurrently. One mutex prevents race conditions on the hash tables, heap, and file writes.
11. **How does safe file saving prevent data corruption?**
    We write to a `.tmp` file first, flush it, and atomically replace the target file using `std::filesystem::rename`.
12. **Why does the server judge answers and compute submission time instead of the browser?**
    A user can modify browser JavaScript via DevTools. Server-side judging ensures participants never see `correctAnswer` and cannot fake verdicts or timestamps.
13. **How do you prevent XSS (Cross-Site Scripting) in the frontend?**
    Every user-controlled string (names, answers, problem text) is rendered with `textContent`, never `innerHTML`.
14. **Why are scores recomputed from submissions when loading `contest.json`?**
    To guarantee data integrity: even if cached totals in the JSON were tampered with or stale, the server rebuilds exact scores from raw submissions.
15. **What happens if a user presses the browser Back button after logging out?**
    `sessionStorage` is cleared on logout, `POST /api/logout` deletes the token on the server, and a `pageshow` listener redirects back to `/login.html`.
