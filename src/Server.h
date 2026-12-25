#ifndef SERVER_H
#define SERVER_H

#include "Auth.h"
#include "HashTable.h"
#include "MaxHeap.h"
#include "Models.h"
#include "Storage.h"
#include "third_party/httplib.h"
#include "third_party/json.hpp"

#include <iostream>
#include <mutex>
#include <string>
#include <vector>

using json = nlohmann::json;

/**
 * Core application server holding all in-memory data structures,
 * protected by a single std::mutex for thread safety across cpp-httplib workers.
 */
class ContestServer {
private:
    std::mutex mtx;
    Storage storage;

    HashTable<std::string, User> userTable;
    HashTable<std::string, Session> sessionTable;
    HashTable<std::string, Problem> problemTable;
    std::vector<std::string> problemOrder;
    HashTable<std::string, Participant> participantTable;
    MaxHeap leaderboardHeap;
    Contest contest;

    static void sendJson(httplib::Response& res, int status, const json& body) {
        res.status = status;
        res.set_content(body.dump(), "application/json; charset=utf-8");
    }

    static void sendError(httplib::Response& res, int status, const std::string& msg) {
        sendJson(res, status, {{"error", msg}});
    }

    static std::string extractBearerToken(const httplib::Request& req) {
        if (!req.has_header("Authorization")) return "";
        std::string auth = req.get_header_value("Authorization");
        const std::string prefix = "Bearer ";
        if (auth.size() <= prefix.size() || auth.compare(0, prefix.size(), prefix) != 0) {
            return "";
        }
        return trimString(auth.substr(prefix.size()));
    }

    /**
     * Checks if a running contest has exceeded its duration and auto-ends it.
     * Must be called with `mtx` locked.
     */
    void checkContestTimeLocked() {
        if (contest.status == "running") {
            long long now = Auth::nowEpoch();
            long long totalSec = static_cast<long long>(contest.durationMinutes) * 60;
            if (now - contest.startTimeEpoch >= totalSec) {
                contest.status = "ended";
                storage.saveContest(contest, problemTable, problemOrder, participantTable);
            }
        }
    }

    long long secondsRemainingLocked() const {
        if (contest.status != "running") return 0;
        long long now = Auth::nowEpoch();
        long long endEpoch = contest.startTimeEpoch + static_cast<long long>(contest.durationMinutes) * 60;
        long long rem = endEpoch - now;
        return rem > 0 ? rem : 0;
    }

    /**
     * Authenticates request via Bearer token and optional role check.
     * Must be called with `mtx` locked.
     */
    Session* authenticateLocked(const httplib::Request& req,
                                httplib::Response& res,
                                const std::string& requiredRole = "") {
        std::string token = extractBearerToken(req);
        Session* sess = Auth::validateSession(sessionTable, token);
        if (sess == nullptr) {
            sendError(res, 401, "Missing or expired session token.");
            return nullptr;
        }
        // Ensure user still exists (e.g., if deleted by admin while logged in)
        if (!userTable.contains(sess->userKey)) {
            sessionTable.remove(token);
            sendError(res, 401, "Account no longer exists.");
            return nullptr;
        }
        const bool facultyRole = requiredRole == "faculty" &&
            (sess->role == "faculty" || sess->role == "admin");
        if (!requiredRole.empty() && sess->role != requiredRole && !facultyRole) {
            sendError(res, 403, "Forbidden: insufficient permissions.");
            return nullptr;
        }
        return sess;
    }

    /**
     * Ensures at least one admin user exists; if not, creates "admin" with a
     * random password and prints it once to the console.
     */
    void ensureDefaultAdminLocked() {
        bool hasAdmin = false;
        userTable.forEach([&hasAdmin](const User& u) {
            if (u.role == "admin") hasAdmin = true;
        });

        if (!hasAdmin) {
            std::string pwd = Auth::generateRandomPassword(14);
            std::string salt = Auth::generateSalt();
            User admin;
            admin.username = "admin";
            admin.key = "admin";
            admin.role = "admin";
            admin.fullName = "Faculty Administrator";
            admin.salt = salt;
            admin.passwordHash = Auth::hashPassword(salt, pwd);
            admin.createdAt = Auth::nowEpoch();

            userTable.insert(admin.key, admin);
            storage.saveUsers(userTable);

            std::cout << "\n====================================================\n";
            std::cout << " [FIRST RUN] No admin found. Created default admin:\n";
            std::cout << "   Username : admin\n";
            std::cout << "   Password : " << pwd << "\n";
            std::cout << " Please save this password and change it after login!\n";
            std::cout << "====================================================\n\n";
        }
    }

    json buildContestJsonLocked() const {
        return {
            {"name", contest.name},
            {"status", contest.status},
            {"durationMinutes", contest.durationMinutes},
            {"startTimeEpoch", contest.startTimeEpoch},
            {"secondsRemaining", secondsRemainingLocked()}
        };
    }

    json buildLeaderboardJsonLocked(int k) const {
        json arr = json::array();
        std::vector<Participant*> top = leaderboardHeap.getTopK(k);
        for (size_t i = 0; i < top.size(); ++i) {
            const Participant* p = top[i];
            arr.push_back({
                {"rank", static_cast<int>(i) + 1},
                {"username", p->username},
                {"fullName", p->fullName},
                {"problemsSolved", p->problemsSolved},
                {"totalPenalty", p->totalPenalty},
                {"lastAcceptedTime", p->lastAcceptedTime}
            });
        }
        return arr;
    }

public:
    explicit ContestServer(const std::string& dataDir = "data")
        : storage(dataDir),
          userTable(32),
          sessionTable(32),
          problemTable(32),
          participantTable(32),
          leaderboardHeap(true) {
        std::lock_guard<std::mutex> lock(mtx);
        storage.loadUsers(userTable);
        storage.loadContest(contest, problemTable, problemOrder, participantTable, leaderboardHeap);
        ensureDefaultAdminLocked();
        checkContestTimeLocked();
    }

    void setupRoutes(httplib::Server& svr, const std::string& publicDir = "public") {
        // Serve static frontend files
        svr.set_mount_point("/", publicDir);

        // Custom 404 handler for unknown pages (and JSON 404 for /api/*)
        svr.set_error_handler([&publicDir](const httplib::Request& req, httplib::Response& res) {
            if (req.path.rfind("/api/", 0) == 0) {
                if (res.body.empty()) {
                    res.set_content("{\"error\":\"Endpoint not found\"}", "application/json; charset=utf-8");
                }
                return;
            }
            if (res.status == 404) {
                std::ifstream f(publicDir + "/404.html");
                if (f.is_open()) {
                    std::string html((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                    res.set_content(html, "text/html; charset=utf-8");
                }
            }
        });

        // ---------------- PUBLIC ENDPOINTS ----------------

        // Public preview for landing page (top 5 + contest status)
        svr.Get("/api/public/preview", [this](const httplib::Request&, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            checkContestTimeLocked();
            sendJson(res, 200, {
                {"contest", buildContestJsonLocked()},
                {"leaderboard", buildLeaderboardJsonLocked(5)}
            });
        });

        // POST /api/register
        svr.Post("/api/register", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string username = trimString(body.value("username", ""));
            std::string fullName = trimString(body.value("fullName", ""));
            std::string password = body.value("password", "");

            std::string err;
            if (!Auth::isValidUsername(username, err)) return sendError(res, 400, err);
            if (!Auth::isValidFullName(fullName, err)) return sendError(res, 400, err);
            if (!Auth::isValidPassword(password, err)) return sendError(res, 400, err);

            std::string key = toLowerKey(username);

            std::lock_guard<std::mutex> lock(mtx);
            if (userTable.contains(key)) {
                return sendError(res, 409, "Username is already taken.");
            }

            std::string salt = Auth::generateSalt();
            User u;
            u.username = username;
            u.key = key;
            u.role = "participant";
            u.fullName = fullName;
            u.salt = salt;
            u.passwordHash = Auth::hashPassword(salt, password);
            u.createdAt = Auth::nowEpoch();

            userTable.insert(key, u);

            Participant p;
            p.key = key;
            p.username = username;
            p.fullName = fullName;
            participantTable.insert(key, p);
            Participant* pPtr = participantTable.find(key);
            if (pPtr != nullptr) {
                leaderboardHeap.insert(pPtr);
            }

            storage.saveUsers(userTable);
            storage.saveContest(contest, problemTable, problemOrder, participantTable);

            sendJson(res, 201, {
                {"message", "Registration successful."},
                {"username", u.username},
                {"role", u.role}
            });
        });

        // POST /api/faculty/register
        svr.Post("/api/faculty/register", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string username = trimString(body.value("username", ""));
            std::string fullName = trimString(body.value("fullName", ""));
            std::string password = body.value("password", "");
            std::string err;
            if (!Auth::isValidUsername(username, err)) return sendError(res, 400, err);
            if (!Auth::isValidFullName(fullName, err)) return sendError(res, 400, err);
            if (!Auth::isValidPassword(password, err)) return sendError(res, 400, err);

            std::string key = toLowerKey(username);
            std::lock_guard<std::mutex> lock(mtx);
            if (userTable.contains(key)) {
                return sendError(res, 409, "Username is already taken.");
            }

            User faculty;
            faculty.username = username;
            faculty.key = key;
            faculty.role = "faculty";
            faculty.fullName = fullName;
            faculty.salt = Auth::generateSalt();
            faculty.passwordHash = Auth::hashPassword(faculty.salt, password);
            faculty.createdAt = Auth::nowEpoch();
            userTable.insert(key, faculty);
            storage.saveUsers(userTable);

            sendJson(res, 201, {
                {"message", "Faculty account created."},
                {"username", faculty.username},
                {"role", faculty.role}
            });
        });

        // POST /api/login
        svr.Post("/api/login", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string username = trimString(body.value("username", ""));
            std::string password = body.value("password", "");
            std::string expectedRole = body.value("role", "");
            if (!expectedRole.empty() && expectedRole != "participant" && expectedRole != "faculty") {
                return sendError(res, 400, "Invalid account type.");
            }
            std::string key = toLowerKey(username);

            std::lock_guard<std::mutex> lock(mtx);
            long long now = Auth::nowEpoch();

            User* u = userTable.find(key);
            if (u == nullptr) {
                return sendError(res, 401, "Invalid username or password");
            }

            if (u->lockedUntil > now) {
                return sendError(res, 429, "Account locked due to 5 failed attempts. Please wait 1 minute.");
            }

            std::string candidateHash = Auth::hashPassword(u->salt, password);
            if (!Auth::constantTimeEquals(candidateHash, u->passwordHash)) {
                u->failedLogins += 1;
                if (u->failedLogins >= 5) {
                    u->lockedUntil = now + 60; // 1 minute lockout
                    u->failedLogins = 0;
                }
                storage.saveUsers(userTable);
                return sendError(res, 401, "Invalid username or password");
            }

            const bool roleMatches = expectedRole.empty() || u->role == expectedRole ||
                (expectedRole == "faculty" && u->role == "admin");
            if (!roleMatches) {
                return sendError(res, 403, "Use the sign-in page for your account type.");
            }

            // Successful login
            u->failedLogins = 0;
            u->lockedUntil = 0;
            storage.saveUsers(userTable);

            Session sess;
            sess.token = Auth::generateToken();
            sess.userKey = u->key;
            sess.role = u->role;
            sess.expiresAt = now + 7200; // 2 hours
            sessionTable.insert(sess.token, sess);

            sendJson(res, 200, {
                {"token", sess.token},
                {"username", u->username},
                {"fullName", u->fullName},
                {"role", u->role},
                {"expiresAt", sess.expiresAt}
            });
        });

        // ---------------- ANY LOGGED-IN USER ----------------

        // POST /api/logout
        svr.Post("/api/logout", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            std::string token = extractBearerToken(req);
            if (!token.empty()) {
                sessionTable.remove(token);
            }
            sendJson(res, 200, {{"message", "Logged out"}});
        });

        // GET /api/me
        svr.Get("/api/me", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res);
            if (!sess) return;
            User* u = userTable.find(sess->userKey);
            sendJson(res, 200, {
                {"username", u->username},
                {"fullName", u->fullName},
                {"role", u->role}
            });
        });

        // POST /api/doubts - participant asks a new doubt
        svr.Post("/api/doubts", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string subject = trimString(body.value("subject", ""));
            std::string question = trimString(body.value("question", ""));
            if (subject.empty()) return sendError(res, 400, "Subject is required.");
            if (subject.size() > 100) return sendError(res, 400, "Subject is too long.");
            if (question.empty()) return sendError(res, 400, "Please describe your doubt.");
            if (question.size() > 2000) return sendError(res, 400, "Doubt is too long.");

            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res, "participant");
            if (!sess) return;

            Participant* part = participantTable.find(sess->userKey);
            if (part == nullptr) {
                return sendError(res, 404, "Student record not found.");
            }

            Doubt doubt;
            doubt.id = "D" + std::to_string(Auth::nowEpoch()) + "-" + std::to_string(part->doubts.size() + 1);
            doubt.subject = subject;
            doubt.question = question;
            doubt.status = "open";
            doubt.createdAt = Auth::nowEpoch();
            part->doubts.push_back(doubt);
            storage.saveContest(contest, problemTable, problemOrder, participantTable);

            sendJson(res, 201, {
                {"message", "Your doubt was submitted."},
                {"doubt", {
                    {"id", doubt.id},
                    {"subject", doubt.subject},
                    {"question", doubt.question},
                    {"answer", ""},
                    {"status", doubt.status},
                    {"createdAt", doubt.createdAt}
                }}
            });
        });

        // GET /api/doubts - participant views their own doubts
        svr.Get("/api/doubts", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res, "participant");
            if (!sess) return;

            Participant* part = participantTable.find(sess->userKey);
            if (part == nullptr) return sendError(res, 404, "Student record not found.");

            json doubts = json::array();
            for (const Doubt& d : part->doubts) {
                doubts.push_back({
                    {"id", d.id}, {"subject", d.subject}, {"question", d.question},
                    {"answer", d.answer}, {"status", d.status}, {"createdAt", d.createdAt}
                });
            }
            sendJson(res, 200, {{"doubts", doubts}});
        });

        // GET /api/doubts/community - participants view questions and responses from all students
        svr.Get("/api/doubts/community", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "participant")) return;

            json doubts = json::array();
            participantTable.forEach([&doubts](const Participant& part) {
                for (const Doubt& d : part.doubts) {
                    doubts.push_back({
                        {"id", d.id},
                        {"subject", d.subject},
                        {"question", d.question},
                        {"answer", d.answer},
                        {"status", d.status},
                        {"createdAt", d.createdAt},
                        {"student", part.fullName},
                        {"username", part.username}
                    });
                }
            });
            sendJson(res, 200, {{"doubts", doubts}});
        });

        // GET /api/contest
        svr.Get("/api/contest", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res)) return;
            checkContestTimeLocked();
            sendJson(res, 200, buildContestJsonLocked());
        });

        // GET /api/leaderboard?k=10
        svr.Get("/api/leaderboard", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res)) return;
            checkContestTimeLocked();

            int k = 10;
            if (req.has_param("k")) {
                try {
                    k = std::stoi(req.get_param_value("k"));
                } catch (...) {
                    k = 10;
                }
            }
            sendJson(res, 200, {{"leaderboard", buildLeaderboardJsonLocked(k)}});
        });

        // GET /api/problems (WITHOUT correctAnswer for participants; admin uses same or sees in admin)
        svr.Get("/api/problems", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res);
            if (!sess) return;

            json arr = json::array();
            for (const std::string& pid : problemOrder) {
                const Problem* p = problemTable.find(pid);
                if (p != nullptr) {
                    json item = {
                        {"id", p->id},
                        {"title", p->title},
                        {"statement", p->statement},
                        {"points", p->points}
                    };
                    if (sess->role == "admin") {
                        item["correctAnswer"] = p->correctAnswer;
                    }
                    arr.push_back(item);
                }
            }
            sendJson(res, 200, {{"problems", arr}});
        });

        // ---------------- PARTICIPANT ONLY ----------------

        // POST /api/submit
        svr.Post("/api/submit", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string problemId = trimString(body.value("problemId", ""));
            std::string answer = trimString(body.value("answer", ""));
            if (problemId.empty()) return sendError(res, 400, "problemId is required.");
            if (answer.empty()) return sendError(res, 400, "Answer cannot be empty.");
            if (answer.size() > 500) return sendError(res, 400, "Answer is too long (max 500 chars).");

            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res, "participant");
            if (!sess) return;

            checkContestTimeLocked();
            if (contest.status != "running") {
                return sendError(res, 400, "Submissions are closed (contest is " + contest.status + ").");
            }

            Participant* part = participantTable.find(sess->userKey);
            if (part == nullptr) {
                return sendError(res, 404, "Participant record not found.");
            }

            long long now = Auth::nowEpoch();
            if (part->lastSubmitEpoch > 0 && (now - part->lastSubmitEpoch) < 3) {
                return sendError(res, 429, "Too fast! Please wait 3 seconds between submissions.");
            }

            Problem* prob = problemTable.find(problemId);
            if (prob == nullptr) {
                return sendError(res, 404, "Problem not found.");
            }

            // Server-side judging: trim & case-insensitive comparison
            std::string normAns = toLowerKey(answer);
            std::string normCorrect = toLowerKey(trimString(prob->correctAnswer));
            std::string verdict = (normAns == normCorrect) ? "AC" : "WA";

            int minute = static_cast<int>((now - contest.startTimeEpoch) / 60);
            if (minute < 0) minute = 0;

            part->lastSubmitEpoch = now;
            part->submissions.push_back({problemId, answer, verdict, minute});

            recomputeParticipantScore(*part);
            leaderboardHeap.updateKey(part);

            storage.saveContest(contest, problemTable, problemOrder, participantTable);

            sendJson(res, 200, {
                {"verdict", verdict},
                {"minute", minute},
                {"problemsSolved", part->problemsSolved},
                {"totalPenalty", part->totalPenalty}
            });
        });

        // GET /api/my/stats
        svr.Get("/api/my/stats", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            Session* sess = authenticateLocked(req, res, "participant");
            if (!sess) return;
            checkContestTimeLocked();

            Participant* part = participantTable.find(sess->userKey);
            if (part == nullptr) {
                return sendError(res, 404, "Participant record not found.");
            }

            // Compute rank using the single tie-breaking comparator without sorting
            int betterCount = 0;
            participantTable.forEach([&betterCount, part](const Participant& other) {
                if (other.key != part->key && isBetterParticipant(other, *part)) {
                    ++betterCount;
                }
            });
            int rank = betterCount + 1;

            json subs = json::array();
            for (const Submission& s : part->submissions) {
                subs.push_back({
                    {"problemId", s.problemId},
                    {"answer", s.answer},
                    {"verdict", s.verdict},
                    {"minute", s.minute}
                });
            }

            sendJson(res, 200, {
                {"rank", rank},
                {"problemsSolved", part->problemsSolved},
                {"totalPenalty", part->totalPenalty},
                {"lastAcceptedTime", part->lastAcceptedTime},
                {"submissions", subs}
            });
        });

        // ---------------- ADMIN ONLY ----------------

        // GET /api/faculty/doubts - view all student doubts
        svr.Get("/api/faculty/doubts", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "faculty")) return;

            json doubts = json::array();
            participantTable.forEach([&doubts](const Participant& part) {
                for (const Doubt& d : part.doubts) {
                    doubts.push_back({
                        {"id", d.id}, {"student", part.fullName}, {"username", part.username},
                        {"subject", d.subject}, {"question", d.question},
                        {"answer", d.answer}, {"status", d.status}, {"createdAt", d.createdAt}
                    });
                }
            });
            sendJson(res, 200, {{"doubts", doubts}});
        });

        // POST /api/faculty/doubts/{id}/answer
        svr.Post(R"(/api/faculty/doubts/([^/]+)/answer)", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string answer = trimString(body.value("answer", ""));
            if (answer.empty()) return sendError(res, 400, "Answer cannot be empty.");
            if (answer.size() > 4000) return sendError(res, 400, "Answer is too long.");

            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "faculty")) return;

            std::string doubtId = req.matches[1];
            bool found = false;
            participantTable.forEach([&](Participant& part) {
                if (found) return;
                for (Doubt& d : part.doubts) {
                    if (d.id == doubtId) {
                        d.answer = answer;
                        d.status = "answered";
                        found = true;
                        break;
                    }
                }
            });

            if (!found) return sendError(res, 404, "Doubt not found.");
            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"message", "Doubt answered."}});
        });

        // POST /api/admin/contest/start
        svr.Post("/api/admin/contest/start", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::string name = trimString(body.value("name", "DoubtSolver"));
            int duration = body.value("durationMinutes", 60);
            if (name.empty() || name.size() > 100) {
                return sendError(res, 400, "Contest name must be 1-100 characters.");
            }
            if (duration < 1 || duration > 1440) {
                return sendError(res, 400, "Duration must be between 1 and 1440 minutes.");
            }

            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            contest.name = name;
            contest.durationMinutes = duration;
            contest.status = "running";
            contest.startTimeEpoch = Auth::nowEpoch();

            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"contest", buildContestJsonLocked()}});
        });

        // POST /api/admin/contest/end
        svr.Post("/api/admin/contest/end", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            contest.status = "ended";
            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"contest", buildContestJsonLocked()}});
        });

        // POST /api/admin/contest/reset
        svr.Post("/api/admin/contest/reset", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            contest.status = "not_started";
            contest.startTimeEpoch = 0;

            leaderboardHeap.clear();
            participantTable.forEach([this](Participant& p) {
                p.problemsSolved = 0;
                p.totalPenalty = 0;
                p.lastAcceptedTime = 0;
                p.lastSubmitEpoch = 0;
                p.submissions.clear();
                p.heapIndex = -1;
                leaderboardHeap.insert(&p);
            });

            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"message", "Contest scores and submissions reset."}, {"contest", buildContestJsonLocked()}});
        });

        // POST /api/admin/problems
        svr.Post("/api/admin/problems", [this](const httplib::Request& req, httplib::Response& res) {
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            Problem p;
            p.id = trimString(body.value("id", ""));
            p.title = trimString(body.value("title", ""));
            p.statement = trimString(body.value("statement", ""));
            p.correctAnswer = trimString(body.value("correctAnswer", ""));
            p.points = body.value("points", 100);

            if (p.id.empty() || p.id.size() > 20) return sendError(res, 400, "Problem ID must be 1-20 chars.");
            if (p.title.empty() || p.title.size() > 100) return sendError(res, 400, "Title must be 1-100 chars.");
            if (p.statement.empty()) return sendError(res, 400, "Statement is required.");
            if (p.correctAnswer.empty()) return sendError(res, 400, "Correct answer is required.");

            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            if (problemTable.contains(p.id)) {
                return sendError(res, 409, "A problem with this ID already exists.");
            }

            problemTable.insert(p.id, p);
            problemOrder.push_back(p.id);
            storage.saveContest(contest, problemTable, problemOrder, participantTable);

            sendJson(res, 201, {{"message", "Problem added."}, {"id", p.id}});
        });

        // PUT /api/admin/problems/{id}
        svr.Put(R"(/api/admin/problems/([^/]+))", [this](const httplib::Request& req, httplib::Response& res) {
            std::string pid = req.matches[1];
            json body;
            try {
                body = json::parse(req.body);
            } catch (...) {
                return sendError(res, 400, "Invalid JSON body.");
            }

            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            Problem* p = problemTable.find(pid);
            if (p == nullptr) return sendError(res, 404, "Problem not found.");

            std::string title = trimString(body.value("title", p->title));
            std::string statement = trimString(body.value("statement", p->statement));
            std::string correctAnswer = trimString(body.value("correctAnswer", p->correctAnswer));
            int points = body.value("points", p->points);

            if (title.empty() || statement.empty() || correctAnswer.empty()) {
                return sendError(res, 400, "Title, statement, and correctAnswer cannot be empty.");
            }

            p->title = title;
            p->statement = statement;
            p->correctAnswer = correctAnswer;
            p->points = points;

            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"message", "Problem updated."}, {"id", p->id}});
        });

        // DELETE /api/admin/problems/{id}
        svr.Delete(R"(/api/admin/problems/([^/]+))", [this](const httplib::Request& req, httplib::Response& res) {
            std::string pid = req.matches[1];
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            if (!problemTable.remove(pid)) {
                return sendError(res, 404, "Problem not found.");
            }
            problemOrder.erase(
                std::remove(problemOrder.begin(), problemOrder.end(), pid),
                problemOrder.end()
            );

            storage.saveContest(contest, problemTable, problemOrder, participantTable);
            sendJson(res, 200, {{"message", "Problem deleted."}});
        });

        // GET /api/admin/participants (supports ?search=username via O(1) HashTable lookup)
        svr.Get("/api/admin/participants", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            json arr = json::array();
            if (req.has_param("search") && !trimString(req.get_param_value("search")).empty()) {
                std::string key = toLowerKey(trimString(req.get_param_value("search")));
                const Participant* p = participantTable.find(key);
                if (p != nullptr) {
                    arr.push_back({
                        {"username", p->username},
                        {"fullName", p->fullName},
                        {"problemsSolved", p->problemsSolved},
                        {"totalPenalty", p->totalPenalty},
                        {"lastAcceptedTime", p->lastAcceptedTime},
                        {"submissionCount", p->submissions.size()}
                    });
                }
                return sendJson(res, 200, {{"participants", arr}, {"lookupMode", "O(1) hash lookup"}});
            }

            participantTable.forEach([&arr](const Participant& p) {
                arr.push_back({
                    {"username", p.username},
                    {"fullName", p.fullName},
                    {"problemsSolved", p.problemsSolved},
                    {"totalPenalty", p.totalPenalty},
                    {"lastAcceptedTime", p.lastAcceptedTime},
                    {"submissionCount", p.submissions.size()}
                });
            });
            sendJson(res, 200, {{"participants", arr}, {"lookupMode", "full scan"}});
        });

        // DELETE /api/admin/participants/{username}
        svr.Delete(R"(/api/admin/participants/([^/]+))", [this](const httplib::Request& req, httplib::Response& res) {
            std::string key = toLowerKey(req.matches[1]);
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            User* u = userTable.find(key);
            if (u != nullptr && u->role == "admin") {
                return sendError(res, 400, "Cannot delete an admin account.");
            }

            Participant* p = participantTable.find(key);
            if (p == nullptr) {
                return sendError(res, 404, "Participant not found.");
            }

            // Remove from heap first while pointer & heapIndex are valid
            if (p->heapIndex >= 0) {
                leaderboardHeap.removeAt(p->heapIndex);
            }
            participantTable.remove(key);
            userTable.remove(key);

            // Invalidate any active sessions for the deleted user
            sessionTable.removeIf([&key](const Session& s) {
                return s.userKey == key;
            });

            storage.saveUsers(userTable);
            storage.saveContest(contest, problemTable, problemOrder, participantTable);

            sendJson(res, 200, {{"message", "Participant removed."}});
        });

        // GET /api/admin/stats (DS Insights)
        svr.Get("/api/admin/stats", [this](const httplib::Request& req, httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mtx);
            if (!authenticateLocked(req, res, "admin")) return;

            long long now = Auth::nowEpoch();
            sessionTable.removeIf([now](const Session& s) {
                return now >= s.expiresAt;
            });

            sendJson(res, 200, {
                {"userTable", {
                    {"size", userTable.size()},
                    {"buckets", userTable.bucketCount()},
                    {"loadFactor", userTable.loadFactor()},
                    {"collisions", userTable.collisionCount()}
                }},
                {"participantTable", {
                    {"size", participantTable.size()},
                    {"buckets", participantTable.bucketCount()},
                    {"loadFactor", participantTable.loadFactor()},
                    {"collisions", participantTable.collisionCount()}
                }},
                {"problemTable", {
                    {"size", problemTable.size()},
                    {"buckets", problemTable.bucketCount()},
                    {"loadFactor", problemTable.loadFactor()},
                    {"collisions", problemTable.collisionCount()}
                }},
                {"sessionTable", {
                    {"activeSessions", sessionTable.size()},
                    {"buckets", sessionTable.bucketCount()},
                    {"loadFactor", sessionTable.loadFactor()},
                    {"collisions", sessionTable.collisionCount()}
                }},
                {"heap", {
                    {"size", leaderboardHeap.size()}
                }}
            });
        });
    }
};

#endif // SERVER_H
