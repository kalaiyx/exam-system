#include "Database.h"
#include "Auth.h"
#include "sqlite3.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {

// Small helper that always frees a SQLite prepared statement when it goes out of scope.
class Stmt {
public:
    sqlite3_stmt* ptr;

    Stmt(sqlite3* db, const char* sql) : ptr(nullptr) {
        if (sqlite3_prepare_v2(db, sql, -1, &ptr, nullptr) != SQLITE_OK) {
            std::cerr << "[SQLite prepare error] " << sqlite3_errmsg(db) << "\n";
            throw AppError(500, "Database error. Please try again.");
        }
    }

    ~Stmt() {
        if (ptr) {
            sqlite3_finalize(ptr);
        }
    }

    Stmt(const Stmt&) = delete;
    Stmt& operator=(const Stmt&) = delete;
};

std::string colText(sqlite3_stmt* stmt, int index) {
    const unsigned char* text = sqlite3_column_text(stmt, index);
    if (!text) return "";
    return reinterpret_cast<const char*>(text);
}

long long colTime(sqlite3_stmt* stmt, int index) {
    std::string text = colText(stmt, index);
    if (text.empty()) return 0;
    try {
        return std::stoll(text);
    } catch (...) {
        return 0;
    }
}

void bindText(sqlite3_stmt* stmt, int index, const std::string& value) {
    sqlite3_bind_text(stmt, index, value.c_str(), -1, SQLITE_TRANSIENT);
}

std::string readFileText(const std::string& path) {
    std::ifstream in(path);
    if (!in.is_open()) {
        throw std::runtime_error("Could not open schema file: " + path);
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

} // namespace

// Concept: constructor. Opens SQLite, turns on foreign keys, loads schema, and seeds starter data.
Database::Database(const std::string& dbPath, const std::string& schemaPath) : db_(nullptr) {
    if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK) {
        std::string msg = db_ ? sqlite3_errmsg(db_) : "Unknown SQLite error";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw std::runtime_error("Failed to open database: " + msg);
    }

    exec("PRAGMA foreign_keys = ON;");
    exec("PRAGMA busy_timeout = 5000;");
    exec(readFileText(schemaPath));
    seed();
}

// Concept: destructor. Closes the database handle cleanly when the server stops.
Database::~Database() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void Database::exec(const std::string& sql) {
    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string detail = errMsg ? errMsg : "SQL error";
        if (errMsg) sqlite3_free(errMsg);
        std::cerr << "[SQLite exec error] " << detail << "\n";
        throw AppError(500, "Database error. Please try again.");
    }
}

void Database::rollbackQuiet() {
    sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
}

int Database::countQuestions() {
    Stmt stmt(db_, "SELECT COUNT(*) FROM questions;");
    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        return sqlite3_column_int(stmt.ptr, 0);
    }
    return 0;
}

void Database::seed() {
    std::lock_guard<std::mutex> lock(mutex_);

    // Add default admin if not present. Change password anytime with --set-admin-password.
    if (!findUserByRegisterUnlocked("ADMIN001").has_value()) {
        std::string salt = randomHex(16);
        std::string hash = hashPassword("Admin@123", salt);
        Stmt stmt(db_,
                  "INSERT INTO users (name, register_no, password_hash, salt, role) "
                  "VALUES (?, ?, ?, ?, 'admin');");
        bindText(stmt.ptr, 1, "Administrator");
        bindText(stmt.ptr, 2, "ADMIN001");
        bindText(stmt.ptr, 3, hash);
        bindText(stmt.ptr, 4, salt);
        if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
            std::cerr << "[Seed admin error] " << sqlite3_errmsg(db_) << "\n";
            throw AppError(500, "Database error while creating default admin.");
        }
    }

    // Add 20 starter questions across GK, Aptitude, English, and Basic C++.
    if (countQuestions() == 0) {
        const std::vector<QuestionRecord> starter = {
            // GK (5)
            {0, "GK", "Which planet is known as the Red Planet?", "Venus", "Mars", "Jupiter", "Saturn", "B"},
            {0, "GK", "Who is known as the Father of the Indian Constitution?", "Mahatma Gandhi", "Jawaharlal Nehru", "Dr. B. R. Ambedkar", "Sardar Patel", "C"},
            {0, "GK", "What is the capital city of Japan?", "Seoul", "Beijing", "Tokyo", "Bangkok", "C"},
            {0, "GK", "Which gas do plants absorb from the atmosphere for photosynthesis?", "Oxygen", "Nitrogen", "Carbon Dioxide", "Hydrogen", "C"},
            {0, "GK", "Which is the largest ocean on Earth?", "Atlantic Ocean", "Indian Ocean", "Arctic Ocean", "Pacific Ocean", "D"},

            // Aptitude (5)
            {0, "Aptitude", "What is 25% of 200?", "25", "40", "50", "75", "C"},
            {0, "Aptitude", "A train travels 120 km in 2 hours. What is its average speed?", "40 km/h", "50 km/h", "60 km/h", "80 km/h", "C"},
            {0, "Aptitude", "Find the next number in the series: 2, 6, 12, 20, ?", "28", "30", "32", "36", "B"},
            {0, "Aptitude", "If 5 pens cost Rs. 75, what is the cost of 8 pens?", "Rs. 100", "Rs. 110", "Rs. 120", "Rs. 135", "C"},
            {0, "Aptitude", "What is the average of 10, 20, 30, 40, and 50?", "25", "30", "35", "40", "B"},

            // English (5)
            {0, "English", "Choose the synonym of 'Rapid'.", "Slow", "Quick", "Weak", "Silent", "B"},
            {0, "English", "Choose the antonym of 'Generous'.", "Kind", "Helpful", "Selfish", "Brave", "C"},
            {0, "English", "Fill in the blank: She ___ to college every morning.", "go", "goes", "going", "gone", "B"},
            {0, "English", "Which word is spelled correctly?", "Definately", "Definitely", "Definatly", "Defenetly", "B"},
            {0, "English", "Identify the verb in: 'The student solved the puzzle quickly.'", "student", "solved", "puzzle", "quickly", "B"},

            // Basic C++ (5)
            {0, "Basic C++", "Which header file is required to use std::cout in C++?", "<stdio.h>", "<iostream>", "<vector>", "<string>", "B"},
            {0, "Basic C++", "Which symbol is used to end most statements in C++?", ":", ".", ";", ",", "C"},
            {0, "Basic C++", "Which OOP concept allows a class to inherit properties from another class?", "Encapsulation", "Inheritance", "Abstraction", "Overloading", "B"},
            {0, "Basic C++", "Which STL container stores key-value pairs in sorted order by key?", "std::vector", "std::stack", "std::map", "std::queue", "C"},
            {0, "Basic C++", "Which keyword is used in C++ to handle exceptions?", "try and catch", "if and else", "switch and case", "for and while", "A"}
        };

        exec("BEGIN TRANSACTION;");
        try {
            Stmt stmt(db_,
                      "INSERT INTO questions (subject, question, option_a, option_b, option_c, option_d, answer) "
                      "VALUES (?, ?, ?, ?, ?, ?, ?);");
            for (const auto& q : starter) {
                sqlite3_reset(stmt.ptr);
                sqlite3_clear_bindings(stmt.ptr);
                bindText(stmt.ptr, 1, q.subject);
                bindText(stmt.ptr, 2, q.question);
                bindText(stmt.ptr, 3, q.optionA);
                bindText(stmt.ptr, 4, q.optionB);
                bindText(stmt.ptr, 5, q.optionC);
                bindText(stmt.ptr, 6, q.optionD);
                bindText(stmt.ptr, 7, q.answer);
                if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
                    std::cerr << "[Seed question error] " << sqlite3_errmsg(db_) << "\n";
                    throw AppError(500, "Database error while seeding questions.");
                }
            }
            exec("COMMIT;");
        } catch (...) {
            rollbackQuiet();
            throw;
        }
    }
}

void Database::createUser(const std::string& name,
                          const std::string& registerNo,
                          const std::string& passwordHash,
                          const std::string& salt,
                          const std::string& role) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Prepared statement protects against SQL injection.
    Stmt stmt(db_,
              "INSERT INTO users (name, register_no, password_hash, salt, role) "
              "VALUES (?, ?, ?, ?, ?);");
    bindText(stmt.ptr, 1, name);
    bindText(stmt.ptr, 2, registerNo);
    bindText(stmt.ptr, 3, passwordHash);
    bindText(stmt.ptr, 4, salt);
    bindText(stmt.ptr, 5, role);

    int rc = sqlite3_step(stmt.ptr);
    if (rc == SQLITE_CONSTRAINT || rc == SQLITE_CONSTRAINT_UNIQUE) {
        throw AppError(409, "This register number is already registered.");
    }
    if (rc != SQLITE_DONE) {
        std::cerr << "[createUser error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Database error. Please try again.");
    }
}

std::optional<LoginUser> Database::findUserByRegisterUnlocked(const std::string& registerNo) {
    Stmt stmt(db_,
              "SELECT id, name, register_no, password_hash, salt, role "
              "FROM users WHERE register_no = ?;");
    bindText(stmt.ptr, 1, registerNo);

    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        LoginUser user;
        user.id = sqlite3_column_int(stmt.ptr, 0);
        user.name = colText(stmt.ptr, 1);
        user.registerNo = colText(stmt.ptr, 2);
        user.passwordHash = colText(stmt.ptr, 3);
        user.salt = colText(stmt.ptr, 4);
        user.role = colText(stmt.ptr, 5);
        return user;
    }
    return std::nullopt;
}

std::optional<LoginUser> Database::findUserByRegister(const std::string& registerNo) {
    std::lock_guard<std::mutex> lock(mutex_);
    return findUserByRegisterUnlocked(registerNo);
}

void Database::createSession(const std::string& token, int userId, long long createdAt) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_, "INSERT INTO sessions (token, user_id, created_at) VALUES (?, ?, ?);");
    bindText(stmt.ptr, 1, token);
    sqlite3_bind_int(stmt.ptr, 2, userId);
    bindText(stmt.ptr, 3, std::to_string(createdAt));
    if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
        std::cerr << "[createSession error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Database error. Please try again.");
    }
}

void Database::deleteSession(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_, "DELETE FROM sessions WHERE token = ?;");
    bindText(stmt.ptr, 1, token);
    sqlite3_step(stmt.ptr);
}

std::optional<SessionUser> Database::findUserBySession(const std::string& token) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_,
              "SELECT u.id, u.name, u.register_no, u.role "
              "FROM sessions s "
              "JOIN users u ON u.id = s.user_id "
              "WHERE s.token = ?;");
    bindText(stmt.ptr, 1, token);

    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        SessionUser user;
        user.id = sqlite3_column_int(stmt.ptr, 0);
        user.name = colText(stmt.ptr, 1);
        user.registerNo = colText(stmt.ptr, 2);
        user.role = colText(stmt.ptr, 3);
        return user;
    }
    return std::nullopt;
}

void Database::setAdminPassword(const std::string& registerNo,
                                const std::string& name,
                                const std::string& passwordHash,
                                const std::string& salt) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto existing = findUserByRegisterUnlocked(registerNo);
    if (existing.has_value()) {
        Stmt stmt(db_,
                  "UPDATE users SET name = ?, password_hash = ?, salt = ?, role = 'admin' "
                  "WHERE register_no = ?;");
        bindText(stmt.ptr, 1, name);
        bindText(stmt.ptr, 2, passwordHash);
        bindText(stmt.ptr, 3, salt);
        bindText(stmt.ptr, 4, registerNo);
        if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
            std::cerr << "[setAdminPassword update error] " << sqlite3_errmsg(db_) << "\n";
            throw AppError(500, "Could not update admin password.");
        }
    } else {
        Stmt stmt(db_,
                  "INSERT INTO users (name, register_no, password_hash, salt, role) "
                  "VALUES (?, ?, ?, ?, 'admin');");
        bindText(stmt.ptr, 1, name);
        bindText(stmt.ptr, 2, registerNo);
        bindText(stmt.ptr, 3, passwordHash);
        bindText(stmt.ptr, 4, salt);
        if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
            std::cerr << "[setAdminPassword insert error] " << sqlite3_errmsg(db_) << "\n";
            throw AppError(500, "Could not create admin account.");
        }
    }
}

std::vector<QuestionRecord> Database::listQuestions() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<QuestionRecord> list;
    Stmt stmt(db_,
              "SELECT id, subject, question, option_a, option_b, option_c, option_d, answer "
              "FROM questions ORDER BY id ASC;");

    while (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        QuestionRecord q;
        q.id = sqlite3_column_int(stmt.ptr, 0);
        q.subject = colText(stmt.ptr, 1);
        q.question = colText(stmt.ptr, 2);
        q.optionA = colText(stmt.ptr, 3);
        q.optionB = colText(stmt.ptr, 4);
        q.optionC = colText(stmt.ptr, 5);
        q.optionD = colText(stmt.ptr, 6);
        q.answer = colText(stmt.ptr, 7);
        list.push_back(std::move(q));
    }
    return list;
}

int Database::insertQuestion(const QuestionRecord& question) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_,
              "INSERT INTO questions (subject, question, option_a, option_b, option_c, option_d, answer) "
              "VALUES (?, ?, ?, ?, ?, ?, ?);");
    bindText(stmt.ptr, 1, question.subject);
    bindText(stmt.ptr, 2, question.question);
    bindText(stmt.ptr, 3, question.optionA);
    bindText(stmt.ptr, 4, question.optionB);
    bindText(stmt.ptr, 5, question.optionC);
    bindText(stmt.ptr, 6, question.optionD);
    bindText(stmt.ptr, 7, question.answer);

    if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
        std::cerr << "[insertQuestion error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Could not add question.");
    }
    return static_cast<int>(sqlite3_last_insert_rowid(db_));
}

bool Database::updateQuestion(const QuestionRecord& question) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_,
              "UPDATE questions "
              "SET subject = ?, question = ?, option_a = ?, option_b = ?, option_c = ?, option_d = ?, answer = ? "
              "WHERE id = ?;");
    bindText(stmt.ptr, 1, question.subject);
    bindText(stmt.ptr, 2, question.question);
    bindText(stmt.ptr, 3, question.optionA);
    bindText(stmt.ptr, 4, question.optionB);
    bindText(stmt.ptr, 5, question.optionC);
    bindText(stmt.ptr, 6, question.optionD);
    bindText(stmt.ptr, 7, question.answer);
    sqlite3_bind_int(stmt.ptr, 8, question.id);

    if (sqlite3_step(stmt.ptr) != SQLITE_DONE) {
        std::cerr << "[updateQuestion error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Could not update question.");
    }
    return sqlite3_changes(db_) > 0;
}

bool Database::deleteQuestion(int questionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_, "DELETE FROM questions WHERE id = ?;");
    sqlite3_bind_int(stmt.ptr, 1, questionId);

    int rc = sqlite3_step(stmt.ptr);
    if (rc == SQLITE_CONSTRAINT || rc == SQLITE_CONSTRAINT_FOREIGNKEY) {
        throw AppError(409, "Cannot delete a question that is already used in a student exam.");
    }
    if (rc != SQLITE_DONE) {
        std::cerr << "[deleteQuestion error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Could not delete question.");
    }
    return sqlite3_changes(db_) > 0;
}

int Database::createAttempt(int userId, long long startTime, const std::vector<int>& questionIds) {
    std::lock_guard<std::mutex> lock(mutex_);
    exec("BEGIN IMMEDIATE;");
    try {
        Stmt attemptStmt(db_,
                         "INSERT INTO attempts (user_id, start_time, submit_time, status) "
                         "VALUES (?, ?, NULL, 'in_progress');");
        sqlite3_bind_int(attemptStmt.ptr, 1, userId);
        bindText(attemptStmt.ptr, 2, std::to_string(startTime));
        if (sqlite3_step(attemptStmt.ptr) != SQLITE_DONE) {
            std::cerr << "[createAttempt error] " << sqlite3_errmsg(db_) << "\n";
            throw AppError(500, "Could not start exam attempt.");
        }
        int attemptId = static_cast<int>(sqlite3_last_insert_rowid(db_));

        Stmt qStmt(db_,
                   "INSERT INTO attempt_questions (attempt_id, question_id, position) "
                   "VALUES (?, ?, ?);");
        for (std::size_t i = 0; i < questionIds.size(); ++i) {
            sqlite3_reset(qStmt.ptr);
            sqlite3_clear_bindings(qStmt.ptr);
            sqlite3_bind_int(qStmt.ptr, 1, attemptId);
            sqlite3_bind_int(qStmt.ptr, 2, questionIds[i]);
            sqlite3_bind_int(qStmt.ptr, 3, static_cast<int>(i));
            if (sqlite3_step(qStmt.ptr) != SQLITE_DONE) {
                std::cerr << "[attempt_questions error] " << sqlite3_errmsg(db_) << "\n";
                throw AppError(500, "Could not save exam questions.");
            }
        }

        exec("COMMIT;");
        return attemptId;
    } catch (...) {
        rollbackQuiet();
        throw;
    }
}

std::optional<Attempt> Database::getAttempt(int attemptId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_,
              "SELECT id, user_id, start_time, submit_time, status "
              "FROM attempts WHERE id = ?;");
    sqlite3_bind_int(stmt.ptr, 1, attemptId);

    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        Attempt a;
        a.id = sqlite3_column_int(stmt.ptr, 0);
        a.userId = sqlite3_column_int(stmt.ptr, 1);
        a.startTime = colTime(stmt.ptr, 2);
        a.submitTime = colTime(stmt.ptr, 3);
        a.status = colText(stmt.ptr, 4);
        return a;
    }
    return std::nullopt;
}

std::optional<Attempt> Database::getOpenAttempt(int userId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_,
              "SELECT id, user_id, start_time, submit_time, status "
              "FROM attempts WHERE user_id = ? AND status = 'in_progress' "
              "ORDER BY id DESC LIMIT 1;");
    sqlite3_bind_int(stmt.ptr, 1, userId);

    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        Attempt a;
        a.id = sqlite3_column_int(stmt.ptr, 0);
        a.userId = sqlite3_column_int(stmt.ptr, 1);
        a.startTime = colTime(stmt.ptr, 2);
        a.submitTime = colTime(stmt.ptr, 3);
        a.status = colText(stmt.ptr, 4);
        return a;
    }
    return std::nullopt;
}

std::vector<QuestionRecord> Database::getAttemptQuestions(int attemptId) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<QuestionRecord> list;
    Stmt stmt(db_,
              "SELECT q.id, q.subject, q.question, q.option_a, q.option_b, q.option_c, q.option_d, q.answer "
              "FROM attempt_questions aq "
              "JOIN questions q ON q.id = aq.question_id "
              "WHERE aq.attempt_id = ? "
              "ORDER BY aq.position ASC;");
    sqlite3_bind_int(stmt.ptr, 1, attemptId);

    while (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        QuestionRecord q;
        q.id = sqlite3_column_int(stmt.ptr, 0);
        q.subject = colText(stmt.ptr, 1);
        q.question = colText(stmt.ptr, 2);
        q.optionA = colText(stmt.ptr, 3);
        q.optionB = colText(stmt.ptr, 4);
        q.optionC = colText(stmt.ptr, 5);
        q.optionD = colText(stmt.ptr, 6);
        q.answer = colText(stmt.ptr, 7);
        list.push_back(std::move(q));
    }
    return list;
}

std::map<int, SavedAnswer> Database::getSavedAnswers(int attemptId) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::map<int, SavedAnswer> saved;
    Stmt stmt(db_,
              "SELECT question_id, chosen_option, marked "
              "FROM responses WHERE attempt_id = ?;");
    sqlite3_bind_int(stmt.ptr, 1, attemptId);

    while (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        int qid = sqlite3_column_int(stmt.ptr, 0);
        SavedAnswer ans;
        ans.chosen = colText(stmt.ptr, 1);
        ans.marked = sqlite3_column_int(stmt.ptr, 2) != 0;
        saved[qid] = ans;
    }
    return saved;
}

void Database::saveAnswer(int attemptId,
                          int userId,
                          int questionId,
                          const std::string& chosen,
                          bool marked,
                          long long now) {
    std::lock_guard<std::mutex> lock(mutex_);

    Stmt checkStmt(db_, "SELECT user_id, start_time, status FROM attempts WHERE id = ?;");
    sqlite3_bind_int(checkStmt.ptr, 1, attemptId);
    if (sqlite3_step(checkStmt.ptr) != SQLITE_ROW) {
        throw AppError(404, "Exam attempt not found.");
    }
    int ownerId = sqlite3_column_int(checkStmt.ptr, 0);
    long long startTime = colTime(checkStmt.ptr, 1);
    std::string status = colText(checkStmt.ptr, 2);

    if (ownerId != userId) {
        throw AppError(403, "You cannot modify another student's exam.");
    }
    if (status != "in_progress") {
        throw AppError(409, "This exam has already been submitted.");
    }
    if (now - startTime > EXAM_TIME_SECONDS) {
        throw AppError(409, "Time is up. Please submit your exam.");
    }

    Stmt qCheck(db_, "SELECT 1 FROM attempt_questions WHERE attempt_id = ? AND question_id = ?;");
    sqlite3_bind_int(qCheck.ptr, 1, attemptId);
    sqlite3_bind_int(qCheck.ptr, 2, questionId);
    if (sqlite3_step(qCheck.ptr) != SQLITE_ROW) {
        throw AppError(400, "Question does not belong to this exam.");
    }

    Stmt upsert(db_,
                "INSERT INTO responses (attempt_id, question_id, chosen_option, marked) "
                "VALUES (?, ?, ?, ?) "
                "ON CONFLICT(attempt_id, question_id) DO UPDATE SET "
                "chosen_option = excluded.chosen_option, marked = excluded.marked;");
    sqlite3_bind_int(upsert.ptr, 1, attemptId);
    sqlite3_bind_int(upsert.ptr, 2, questionId);
    if (chosen.empty()) {
        sqlite3_bind_null(upsert.ptr, 3);
    } else {
        bindText(upsert.ptr, 3, chosen);
    }
    sqlite3_bind_int(upsert.ptr, 4, marked ? 1 : 0);

    if (sqlite3_step(upsert.ptr) != SQLITE_DONE) {
        std::cerr << "[saveAnswer error] " << sqlite3_errmsg(db_) << "\n";
        throw AppError(500, "Could not save your answer.");
    }
}

StoreState Database::storeResultIfOpen(int attemptId,
                                       int userId,
                                       int score,
                                       int total,
                                       double percentage,
                                       int correct,
                                       int wrong,
                                       int skipped,
                                       const std::string& status,
                                       long long submitTime) {
    std::lock_guard<std::mutex> lock(mutex_);
    exec("BEGIN IMMEDIATE;");
    try {
        Stmt checkStmt(db_, "SELECT user_id, status FROM attempts WHERE id = ?;");
        sqlite3_bind_int(checkStmt.ptr, 1, attemptId);
        if (sqlite3_step(checkStmt.ptr) != SQLITE_ROW) {
            rollbackQuiet();
            return StoreState::NotFound;
        }
        int ownerId = sqlite3_column_int(checkStmt.ptr, 0);
        std::string currentStatus = colText(checkStmt.ptr, 1);
        if (ownerId != userId) {
            rollbackQuiet();
            return StoreState::NotOwner;
        }
        if (currentStatus != "in_progress") {
            rollbackQuiet();
            return StoreState::AlreadyDone;
        }

        Stmt updateAttempt(db_,
                           "UPDATE attempts SET status = 'submitted', submit_time = ? "
                           "WHERE id = ? AND status = 'in_progress';");
        bindText(updateAttempt.ptr, 1, std::to_string(submitTime));
        sqlite3_bind_int(updateAttempt.ptr, 2, attemptId);
        if (sqlite3_step(updateAttempt.ptr) != SQLITE_DONE || sqlite3_changes(db_) == 0) {
            rollbackQuiet();
            return StoreState::AlreadyDone;
        }

        Stmt insertRes(db_,
                       "INSERT INTO results (attempt_id, score, total, percentage, correct, wrong, skipped, status) "
                       "VALUES (?, ?, ?, ?, ?, ?, ?, ?);");
        sqlite3_bind_int(insertRes.ptr, 1, attemptId);
        sqlite3_bind_int(insertRes.ptr, 2, score);
        sqlite3_bind_int(insertRes.ptr, 3, total);
        sqlite3_bind_double(insertRes.ptr, 4, percentage);
        sqlite3_bind_int(insertRes.ptr, 5, correct);
        sqlite3_bind_int(insertRes.ptr, 6, wrong);
        sqlite3_bind_int(insertRes.ptr, 7, skipped);
        bindText(insertRes.ptr, 8, status);
        if (sqlite3_step(insertRes.ptr) != SQLITE_DONE) {
            std::cerr << "[storeResultIfOpen error] " << sqlite3_errmsg(db_) << "\n";
            throw AppError(500, "Could not save exam result.");
        }

        exec("COMMIT;");
        return StoreState::Saved;
    } catch (...) {
        rollbackQuiet();
        throw;
    }
}

std::vector<ResultRow> Database::queryResults(const char* sql,
                                              int userId,
                                              const std::string& registerNo,
                                              int mode) {
    std::vector<ResultRow> rows;
    Stmt stmt(db_, sql);
    if (mode == 1) {
        sqlite3_bind_int(stmt.ptr, 1, userId);
    } else if (mode == 2) {
        std::string pattern = "%" + registerNo + "%";
        bindText(stmt.ptr, 1, pattern);
    }

    while (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        ResultRow r;
        r.resultId = sqlite3_column_int(stmt.ptr, 0);
        r.attemptId = sqlite3_column_int(stmt.ptr, 1);
        r.userId = sqlite3_column_int(stmt.ptr, 2);
        r.name = colText(stmt.ptr, 3);
        r.registerNo = colText(stmt.ptr, 4);
        r.score = sqlite3_column_int(stmt.ptr, 5);
        r.total = sqlite3_column_int(stmt.ptr, 6);
        r.percentage = sqlite3_column_double(stmt.ptr, 7);
        r.correct = sqlite3_column_int(stmt.ptr, 8);
        r.wrong = sqlite3_column_int(stmt.ptr, 9);
        r.skipped = sqlite3_column_int(stmt.ptr, 10);
        r.status = colText(stmt.ptr, 11);
        r.startTime = colTime(stmt.ptr, 12);
        r.submitTime = colTime(stmt.ptr, 13);
        rows.push_back(std::move(r));
    }
    return rows;
}

std::optional<ResultRow> Database::findResult(int attemptId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT r.id, r.attempt_id, u.id, u.name, u.register_no, "
        "r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status, "
        "a.start_time, a.submit_time "
        "FROM results r "
        "JOIN attempts a ON a.id = r.attempt_id "
        "JOIN users u ON u.id = a.user_id "
        "WHERE r.attempt_id = ?;";
    auto rows = queryResults(sql, attemptId, "", 1);
    if (rows.empty()) return std::nullopt;
    return rows.front();
}

std::vector<ResultRow> Database::resultsForUser(int userId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT r.id, r.attempt_id, u.id, u.name, u.register_no, "
        "r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status, "
        "a.start_time, a.submit_time "
        "FROM results r "
        "JOIN attempts a ON a.id = r.attempt_id "
        "JOIN users u ON u.id = a.user_id "
        "WHERE u.id = ? "
        "ORDER BY a.id DESC;";
    return queryResults(sql, userId, "", 1);
}

std::vector<ResultRow> Database::allResults(const std::string& registerNo) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (registerNo.empty()) {
        const char* sql =
            "SELECT r.id, r.attempt_id, u.id, u.name, u.register_no, "
            "r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status, "
            "a.start_time, a.submit_time "
            "FROM results r "
            "JOIN attempts a ON a.id = r.attempt_id "
            "JOIN users u ON u.id = a.user_id "
            "ORDER BY r.score DESC, a.id DESC;";
        return queryResults(sql, 0, "", 0);
    }
    const char* sql =
        "SELECT r.id, r.attempt_id, u.id, u.name, u.register_no, "
        "r.score, r.total, r.percentage, r.correct, r.wrong, r.skipped, r.status, "
        "a.start_time, a.submit_time "
        "FROM results r "
        "JOIN attempts a ON a.id = r.attempt_id "
        "JOIN users u ON u.id = a.user_id "
        "WHERE u.register_no LIKE ? "
        "ORDER BY r.score DESC, a.id DESC;";
    return queryResults(sql, 0, registerNo, 2);
}

int Database::countStudents() {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_, "SELECT COUNT(*) FROM users WHERE role = 'student';");
    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        return sqlite3_column_int(stmt.ptr, 0);
    }
    return 0;
}

int Database::countResults(const std::string& status) {
    std::lock_guard<std::mutex> lock(mutex_);
    Stmt stmt(db_, "SELECT COUNT(*) FROM results WHERE status = ?;");
    bindText(stmt.ptr, 1, status);
    if (sqlite3_step(stmt.ptr) == SQLITE_ROW) {
        return sqlite3_column_int(stmt.ptr, 0);
    }
    return 0;
}
