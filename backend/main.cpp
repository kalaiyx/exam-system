#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include "httplib.h"
#include "json.hpp"

#include "AppError.h"
#include "Auth.h"
#include "Database.h"
#include "Exam.h"
#include "Result.h"
#include "User.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using json = nlohmann::json;

namespace {

long long nowSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string trim(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toUpper(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool isValidOption(const std::string& opt) {
    return opt == "A" || opt == "B" || opt == "C" || opt == "D";
}

void sendJson(httplib::Response& res, int status, const json& body) {
    res.status = status;
    res.set_content(body.dump(), "application/json; charset=utf-8");
}

json parseBody(const httplib::Request& req) {
    if (req.body.empty()) {
        throw AppError(400, "Request body is empty.");
    }
    try {
        return json::parse(req.body);
    } catch (...) {
        throw AppError(400, "Invalid JSON format.");
    }
}

std::string getString(const json& body, const std::string& key) {
    if (!body.contains(key) || !body[key].is_string()) {
        return "";
    }
    return trim(body[key].get<std::string>());
}

std::string extractToken(const httplib::Request& req) {
    std::string auth = req.get_header_value("Authorization");
    const std::string prefix = "Bearer ";
    if (auth.rfind(prefix, 0) == 0 && auth.size() > prefix.size()) {
        return trim(auth.substr(prefix.size()));
    }

    // Fallback to cookie so file downloads (CSV export) work seamlessly in the browser.
    std::string cookie = req.get_header_value("Cookie");
    const std::string key = "exam_token=";
    std::size_t pos = cookie.find(key);
    if (pos != std::string::npos) {
        std::size_t start = pos + key.size();
        std::size_t end = cookie.find(';', start);
        return trim(cookie.substr(start, end == std::string::npos ? std::string::npos : end - start));
    }
    return "";
}

std::unique_ptr<User> requireAuth(const httplib::Request& req, Database& db) {
    std::string token = extractToken(req);
    if (token.empty()) {
        throw AppError(401, "Please log in to continue.");
    }
    auto session = db.findUserBySession(token);
    if (!session.has_value()) {
        throw AppError(401, "Your session expired. Please log in again.");
    }
    return makeUser(session->id, session->name, session->registerNo, session->role);
}

std::unique_ptr<User> requireRole(const httplib::Request& req,
                                  Database& db,
                                  const std::string& requiredRole) {
    auto user = requireAuth(req, db);
    if (user->getRole() != requiredRole) {
        throw AppError(403, "You do not have permission to access this resource.");
    }
    return user;
}

// Concept: exception handling. One wrapper converts AppError/std::exception into safe JSON.
template <typename Fn>
void handleRoute(httplib::Response& res, Fn&& fn) {
    try {
        fn();
    } catch (const AppError& e) {
        sendJson(res, e.status, json{{"ok", false}, {"message", e.what()}});
    } catch (const std::exception& e) {
        std::cerr << "[Server error] " << e.what() << "\n";
        sendJson(res, 500, json{{"ok", false}, {"message", "Something went wrong. Please try again."}});
    }
}

json questionToJsonPublic(const QuestionRecord& q) {
    // IMPORTANT: Never send the correct answer to the browser before submission!
    return json{
        {"id", q.id},
        {"subject", q.subject},
        {"question", q.question},
        {"optionA", q.optionA},
        {"optionB", q.optionB},
        {"optionC", q.optionC},
        {"optionD", q.optionD}
    };
}

json questionToJsonAdmin(const QuestionRecord& q) {
    return json{
        {"id", q.id},
        {"subject", q.subject},
        {"question", q.question},
        {"optionA", q.optionA},
        {"optionB", q.optionB},
        {"optionC", q.optionC},
        {"optionD", q.optionD},
        {"answer", q.answer}
    };
}

QuestionRecord validateQuestionInput(const json& body, int id) {
    QuestionRecord q;
    q.id = id;
    q.subject = getString(body, "subject");
    q.question = getString(body, "question");
    q.optionA = getString(body, "optionA");
    q.optionB = getString(body, "optionB");
    q.optionC = getString(body, "optionC");
    q.optionD = getString(body, "optionD");
    q.answer = toUpper(getString(body, "answer"));

    if (q.subject.empty() || q.question.empty() || q.optionA.empty() ||
        q.optionB.empty() || q.optionC.empty() || q.optionD.empty()) {
        throw AppError(400, "All question fields and options are required.");
    }
    if (!isValidOption(q.answer)) {
        throw AppError(400, "Correct answer must be A, B, C, or D.");
    }
    return q;
}

std::string csvEscape(const std::string& field) {
    bool needsQuotes = field.find_first_of(",\"\r\n") != std::string::npos;
    if (!needsQuotes) return field;
    std::string out = "\"";
    for (char c : field) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

// Helper to grade and store a student's attempt if still open.
ResultRow finalizeAttempt(Database& db, const Exam& exam, const Attempt& attempt, int userId, long long now) {
    auto questions = db.getAttemptQuestions(attempt.id);
    auto saved = db.getSavedAnswers(attempt.id);

    std::map<int, std::string> answers;
    for (const auto& pair : saved) {
        answers[pair.first] = pair.second.chosen;
    }

    GradeCount counts = exam.grade(questions, answers);
    Result result(counts.correct, counts.wrong, counts.skipped);

    long long submitTime = std::min(now, attempt.startTime + EXAM_TIME_SECONDS);
    if (submitTime < attempt.startTime) submitTime = attempt.startTime;

    StoreState state = db.storeResultIfOpen(attempt.id,
                                            userId,
                                            result.getScore(),
                                            result.getTotal(),
                                            result.getPercentage(),
                                            result.getCorrect(),
                                            result.getWrong(),
                                            result.getSkipped(),
                                            result.getStatus(),
                                            submitTime);

    if (state == StoreState::NotFound) {
        throw AppError(404, "Exam attempt not found.");
    }
    if (state == StoreState::NotOwner) {
        throw AppError(403, "You cannot submit another student's exam.");
    }
    if (state == StoreState::AlreadyDone) {
        throw AppError(409, "This exam has already been submitted.");
    }

    auto stored = db.findResult(attempt.id);
    if (!stored.has_value()) {
        throw AppError(500, "Could not load saved result.");
    }
    return *stored;
}

json buildResultJson(const ResultRow& row, Database& db, const Exam& exam) {
    auto questions = db.getAttemptQuestions(row.attemptId);
    auto saved = db.getSavedAnswers(row.attemptId);

    std::map<int, std::string> answers;
    for (const auto& pair : saved) {
        answers[pair.first] = pair.second.chosen;
    }

    auto subjects = exam.subjectScores(questions, answers);
    json subjectArr = json::array();
    for (const auto& s : subjects) {
        subjectArr.push_back(json{
            {"subject", s.subject},
            {"correct", s.correct},
            {"total", s.total}
        });
    }

    json reviewArr = json::array();
    for (const auto& q : questions) {
        std::string chosen;
        auto it = answers.find(q.id);
        if (it != answers.end()) chosen = it->second;

        std::string outcome = "skipped";
        if (!chosen.empty()) {
            outcome = (chosen == q.answer) ? "correct" : "wrong";
        }

        reviewArr.push_back(json{
            {"id", q.id},
            {"subject", q.subject},
            {"question", q.question},
            {"optionA", q.optionA},
            {"optionB", q.optionB},
            {"optionC", q.optionC},
            {"optionD", q.optionD},
            {"correctOption", q.answer},
            {"chosenOption", chosen},
            {"outcome", outcome}
        });
    }

    long long timeTaken = row.submitTime >= row.startTime ? (row.submitTime - row.startTime) : 0;
    if (timeTaken > EXAM_TIME_SECONDS) timeTaken = EXAM_TIME_SECONDS;

    return json{
        {"resultId", row.resultId},
        {"attemptId", row.attemptId},
        {"name", row.name},
        {"registerNo", row.registerNo},
        {"score", row.score},
        {"total", row.total},
        {"percentage", row.percentage},
        {"correct", row.correct},
        {"wrong", row.wrong},
        {"skipped", row.skipped},
        {"status", row.status},
        {"startTime", row.startTime},
        {"submitTime", row.submitTime},
        {"timeTakenSeconds", timeTaken},
        {"subjects", subjectArr},
        {"review", reviewArr}
    };
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        std::filesystem::create_directories("database");
        const std::string dbPath = "database/exam.db";
        const std::string schemaPath = "database/schema.sql";

        Database db(dbPath, schemaPath);
        Exam exam;

        // CLI helper to change the default admin password safely.
        // Example: .\exam-server.exe --set-admin-password MyNewPass123
        if (argc >= 3 && std::string(argv[1]) == "--set-admin-password") {
            std::string newPass = argv[2];
            if (newPass.size() < 6) {
                std::cerr << "Error: password must be at least 6 characters.\n";
                return 1;
            }
            std::string regNo = "ADMIN001";
            if (argc >= 5 && std::string(argv[3]) == "--admin-reg") {
                regNo = toUpper(argv[4]);
            }
            std::string salt = randomHex(16);
            std::string hash = hashPassword(newPass, salt);
            db.setAdminPassword(regNo, "Administrator", hash, salt);
            std::cout << "Admin password updated for " << regNo << ".\n";
            return 0;
        }

        httplib::Server server;

        // Serve static HTML/CSS/JS files from frontend/.
        if (!server.set_mount_point("/", "frontend")) {
            std::cerr << "Warning: Could not mount frontend/ folder. Run server from exam-system/ root.\n";
        }

        // POST /api/register
        server.Post("/api/register", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                json body = parseBody(req);
                std::string name = getString(body, "name");
                std::string registerNo = toUpper(getString(body, "registerNo"));
                std::string password = body.contains("password") && body["password"].is_string()
                                           ? body["password"].get<std::string>()
                                           : "";
                std::string confirmPassword = body.contains("confirmPassword") && body["confirmPassword"].is_string()
                                                  ? body["confirmPassword"].get<std::string>()
                                                  : "";

                if (name.size() < 2) {
                    throw AppError(400, "Please enter your full name (at least 2 characters).");
                }
                if (registerNo.size() < 3 || registerNo.size() > 30) {
                    throw AppError(400, "Register number must be between 3 and 30 characters.");
                }
                if (password.size() < 6) {
                    throw AppError(400, "Password must be at least 6 characters long.");
                }
                if (password != confirmPassword) {
                    throw AppError(400, "Password and confirm password do not match.");
                }

                std::string salt = randomHex(16);
                std::string hash = hashPassword(password, salt);
                db.createUser(name, registerNo, hash, salt, "student");

                sendJson(res, 201, json{
                    {"ok", true},
                    {"message", "Registration successful! You can now log in."}
                });
            });
        });

        // POST /api/login
        server.Post("/api/login", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                json body = parseBody(req);
                std::string registerNo = toUpper(getString(body, "registerNo"));
                std::string password = body.contains("password") && body["password"].is_string()
                                           ? body["password"].get<std::string>()
                                           : "";

                if (registerNo.empty() || password.empty()) {
                    throw AppError(400, "Please enter both register number and password.");
                }

                auto found = db.findUserByRegister(registerNo);
                if (!found.has_value()) {
                    throw AppError(401, "Invalid register number or password.");
                }

                std::string expectedHash = hashPassword(password, found->salt);
                if (expectedHash != found->passwordHash) {
                    throw AppError(401, "Invalid register number or password.");
                }

                std::string token = randomHex(24);
                db.createSession(token, found->id, nowSeconds());

                // Concept: polymorphism. homePage() returns /dashboard.html for Student and /admin.html for Admin.
                auto user = makeUser(found->id, found->name, found->registerNo, found->role);

                res.set_header("Set-Cookie",
                               "exam_token=" + token + "; Path=/; HttpOnly; SameSite=Lax");

                sendJson(res, 200, json{
                    {"ok", true},
                    {"message", "Login successful."},
                    {"token", token},
                    {"redirect", user->homePage()},
                    {"user", {
                        {"id", user->getId()},
                        {"name", user->getName()},
                        {"registerNo", user->getRegisterNo()},
                        {"role", user->getRole()},
                        {"homePage", user->homePage()}
                    }}
                });
            });
        });

        // POST /api/logout
        server.Post("/api/logout", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                std::string token = extractToken(req);
                if (!token.empty()) {
                    db.deleteSession(token);
                }
                res.set_header("Set-Cookie",
                               "exam_token=; Path=/; Max-Age=0; HttpOnly; SameSite=Lax");
                sendJson(res, 200, json{{"ok", true}, {"message", "Logged out successfully."}});
            });
        });

        // GET /api/me
        server.Get("/api/me", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireAuth(req, db);
                sendJson(res, 200, json{
                    {"ok", true},
                    {"user", {
                        {"id", user->getId()},
                        {"name", user->getName()},
                        {"registerNo", user->getRegisterNo()},
                        {"role", user->getRole()},
                        {"homePage", user->homePage()}
                    }}
                });
            });
        });

        // POST /api/exam/start
        server.Post("/api/exam/start", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireRole(req, db, "student");
                long long now = nowSeconds();

                auto open = db.getOpenAttempt(user->getId());
                if (open.has_value()) {
                    long long remaining = (open->startTime + EXAM_TIME_SECONDS) - now;
                    if (remaining <= 0) {
                        // Previous attempt timed out — auto-submit it first!
                        ResultRow row = finalizeAttempt(db, exam, *open, user->getId(), now);
                        sendJson(res, 200, json{
                            {"ok", true},
                            {"autoSubmitted", true},
                            {"attemptId", row.attemptId},
                            {"message", "Your previous exam timer ended and was auto-submitted."}
                        });
                        return;
                    }

                    auto questions = db.getAttemptQuestions(open->id);
                    auto saved = db.getSavedAnswers(open->id);

                    json qArr = json::array();
                    for (const auto& q : questions) {
                        qArr.push_back(questionToJsonPublic(q));
                    }
                    json savedObj = json::object();
                    for (const auto& pair : saved) {
                        savedObj[std::to_string(pair.first)] = json{
                            {"chosenOption", pair.second.chosen},
                            {"marked", pair.second.marked}
                        };
                    }

                    sendJson(res, 200, json{
                        {"ok", true},
                        {"resumed", true},
                        {"attemptId", open->id},
                        {"startTime", open->startTime},
                        {"timeLimitSeconds", EXAM_TIME_SECONDS},
                        {"remainingSeconds", remaining},
                        {"questions", qArr},
                        {"savedAnswers", savedObj}
                    });
                    return;
                }

                // Pick 10 random questions for a brand-new attempt.
                auto allQuestions = db.listQuestions();
                auto picked = exam.pickRandom(allQuestions, EXAM_QUESTION_COUNT);

                std::vector<int> qIds;
                qIds.reserve(picked.size());
                for (const auto& q : picked) qIds.push_back(q.id);

                int attemptId = db.createAttempt(user->getId(), now, qIds);

                json qArr = json::array();
                for (const auto& q : picked) {
                    qArr.push_back(questionToJsonPublic(q));
                }

                sendJson(res, 201, json{
                    {"ok", true},
                    {"resumed", false},
                    {"attemptId", attemptId},
                    {"startTime", now},
                    {"timeLimitSeconds", EXAM_TIME_SECONDS},
                    {"remainingSeconds", EXAM_TIME_SECONDS},
                    {"questions", qArr},
                    {"savedAnswers", json::object()}
                });
            });
        });

        // POST /api/exam/save
        server.Post("/api/exam/save", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireRole(req, db, "student");
                json body = parseBody(req);

                if (!body.contains("attemptId") || !body["attemptId"].is_number_integer() ||
                    !body.contains("questionId") || !body["questionId"].is_number_integer()) {
                    throw AppError(400, "Attempt ID and Question ID are required.");
                }

                int attemptId = body["attemptId"].get<int>();
                int questionId = body["questionId"].get<int>();
                std::string chosen = toUpper(getString(body, "chosenOption"));
                bool marked = body.contains("marked") && body["marked"].is_boolean()
                                  ? body["marked"].get<bool>()
                                  : false;

                if (!chosen.empty() && !isValidOption(chosen)) {
                    throw AppError(400, "Selected option must be A, B, C, or D.");
                }

                db.saveAnswer(attemptId, user->getId(), questionId, chosen, marked, nowSeconds());
                sendJson(res, 200, json{{"ok", true}, {"message", "Answer saved."}});
            });
        });

        // POST /api/exam/submit
        server.Post("/api/exam/submit", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireRole(req, db, "student");
                json body = parseBody(req);

                if (!body.contains("attemptId") || !body["attemptId"].is_number_integer()) {
                    throw AppError(400, "Attempt ID is required.");
                }
                int attemptId = body["attemptId"].get<int>();

                auto attempt = db.getAttempt(attemptId);
                if (!attempt.has_value()) {
                    throw AppError(404, "Exam attempt not found.");
                }
                if (attempt->userId != user->getId()) {
                    throw AppError(403, "You cannot submit another student's exam.");
                }
                if (attempt->status != "in_progress") {
                    throw AppError(409, "This exam has already been submitted.");
                }

                ResultRow row = finalizeAttempt(db, exam, *attempt, user->getId(), nowSeconds());
                sendJson(res, 200, json{
                    {"ok", true},
                    {"message", "Exam submitted successfully."},
                    {"result", buildResultJson(row, db, exam)}
                });
            });
        });

        // GET /api/results/me
        server.Get("/api/results/me", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireRole(req, db, "student");
                auto rows = db.resultsForUser(user->getId());

                int bestScore = 0;
                int bestTotal = EXAM_QUESTION_COUNT;
                double bestPercentage = 0.0;
                bool hasAttempts = !rows.empty();

                json arr = json::array();
                for (const auto& r : rows) {
                    if (r.percentage > bestPercentage ||
                        (r.percentage == bestPercentage && r.score > bestScore)) {
                        bestPercentage = r.percentage;
                        bestScore = r.score;
                        bestTotal = r.total;
                    }
                    arr.push_back(json{
                        {"resultId", r.resultId},
                        {"attemptId", r.attemptId},
                        {"score", r.score},
                        {"total", r.total},
                        {"percentage", r.percentage},
                        {"correct", r.correct},
                        {"wrong", r.wrong},
                        {"skipped", r.skipped},
                        {"status", r.status},
                        {"startTime", r.startTime},
                        {"submitTime", r.submitTime}
                    });
                }

                sendJson(res, 200, json{
                    {"ok", true},
                    {"results", arr},
                    {"best", {
                        {"hasAttempts", hasAttempts},
                        {"score", bestScore},
                        {"total", bestTotal},
                        {"percentage", bestPercentage}
                    }}
                });
            });
        });

        // GET /api/results/{id}
        server.Get(R"(/api/results/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                auto user = requireAuth(req, db);
                int attemptId = std::stoi(req.matches[1].str());

                auto row = db.findResult(attemptId);
                if (!row.has_value()) {
                    throw AppError(404, "Result not found.");
                }
                if (user->getRole() != "admin" && row->userId != user->getId()) {
                    throw AppError(403, "You do not have permission to view this result.");
                }

                sendJson(res, 200, json{
                    {"ok", true},
                    {"result", buildResultJson(*row, db, exam)}
                });
            });
        });

        // GET /api/admin/questions
        server.Get("/api/admin/questions", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                auto list = db.listQuestions();
                json arr = json::array();
                for (const auto& q : list) {
                    arr.push_back(questionToJsonAdmin(q));
                }
                sendJson(res, 200, json{{"ok", true}, {"questions", arr}});
            });
        });

        // POST /api/admin/questions
        server.Post("/api/admin/questions", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                json body = parseBody(req);
                QuestionRecord q = validateQuestionInput(body, 0);
                q.id = db.insertQuestion(q);
                sendJson(res, 201, json{
                    {"ok", true},
                    {"message", "Question added successfully."},
                    {"question", questionToJsonAdmin(q)}
                });
            });
        });

        // PUT /api/admin/questions/{id}
        server.Put(R"(/api/admin/questions/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                int id = std::stoi(req.matches[1].str());
                json body = parseBody(req);
                QuestionRecord q = validateQuestionInput(body, id);
                if (!db.updateQuestion(q)) {
                    throw AppError(404, "Question not found.");
                }
                sendJson(res, 200, json{
                    {"ok", true},
                    {"message", "Question updated successfully."},
                    {"question", questionToJsonAdmin(q)}
                });
            });
        });

        // DELETE /api/admin/questions/{id}
        server.Delete(R"(/api/admin/questions/(\d+))", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                int id = std::stoi(req.matches[1].str());
                if (!db.deleteQuestion(id)) {
                    throw AppError(404, "Question not found.");
                }
                sendJson(res, 200, json{
                    {"ok", true},
                    {"message", "Question deleted successfully."}
                });
            });
        });

        // GET /api/admin/results
        server.Get("/api/admin/results", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                std::string search = req.has_param("registerNo") ? trim(req.get_param_value("registerNo")) : "";
                auto rows = db.allResults(search);

                // Concept: STL sort. Sort results by score (highest first) to make the rank list.
                std::sort(rows.begin(), rows.end(), [](const ResultRow& a, const ResultRow& b) {
                    if (a.percentage != b.percentage) return a.percentage > b.percentage;
                    if (a.score != b.score) return a.score > b.score;
                    long long timeA = a.submitTime - a.startTime;
                    long long timeB = b.submitTime - b.startTime;
                    return timeA < timeB;
                });

                json arr = json::array();
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    const auto& r = rows[i];
                    arr.push_back(json{
                        {"rank", static_cast<int>(i + 1)},
                        {"resultId", r.resultId},
                        {"attemptId", r.attemptId},
                        {"name", r.name},
                        {"registerNo", r.registerNo},
                        {"score", r.score},
                        {"total", r.total},
                        {"percentage", r.percentage},
                        {"correct", r.correct},
                        {"wrong", r.wrong},
                        {"skipped", r.skipped},
                        {"status", r.status},
                        {"startTime", r.startTime},
                        {"submitTime", r.submitTime}
                    });
                }

                sendJson(res, 200, json{
                    {"ok", true},
                    {"results", arr},
                    {"stats", {
                        {"totalStudents", db.countStudents()},
                        {"passCount", db.countResults("PASS")},
                        {"failCount", db.countResults("FAIL")}
                    }}
                });
            });
        });

        // GET /api/admin/export
        server.Get("/api/admin/export", [&](const httplib::Request& req, httplib::Response& res) {
            handleRoute(res, [&]() {
                requireRole(req, db, "admin");
                auto rows = db.allResults("");

                std::sort(rows.begin(), rows.end(), [](const ResultRow& a, const ResultRow& b) {
                    if (a.percentage != b.percentage) return a.percentage > b.percentage;
                    return a.score > b.score;
                });

                std::ostringstream csv;
                csv << "Rank,Name,Register No,Score,Total,Percentage,Correct,Wrong,Skipped,Status\n";
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    const auto& r = rows[i];
                    csv << (i + 1) << ","
                        << csvEscape(r.name) << ","
                        << csvEscape(r.registerNo) << ","
                        << r.score << ","
                        << r.total << ","
                        << r.percentage << ","
                        << r.correct << ","
                        << r.wrong << ","
                        << r.skipped << ","
                        << csvEscape(r.status) << "\n";
                }

                std::string csvText = csv.str();

                // Concept: file handling. Export the rank list to a CSV file on disk.
                std::ofstream out("database/results_export.csv");
                if (out.is_open()) {
                    out << csvText;
                    out.close();
                }

                res.set_header("Content-Disposition", "attachment; filename=\"exam_results.csv\"");
                res.set_content(csvText, "text/csv; charset=utf-8");
            });
        });

        int port = 8080;
        if (const char* envPort = std::getenv("PORT")) {
            try {
                port = std::stoi(envPort);
            } catch (...) {
                port = 8080;
            }
        }

        std::cout << "=========================================\n";
        std::cout << " Online Examination System Server Ready!\n";
        std::cout << " Open: http://localhost:" << port << "\n";
        std::cout << " Default Admin: ADMIN001 / Admin@123\n";
        std::cout << "=========================================\n";

        if (!server.listen("127.0.0.1", port)) {
            std::cerr << "Error: Could not start server on port " << port << ".\n";
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Fatal startup error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
