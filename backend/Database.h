#pragma once

#include "AppError.h"
#include "Exam.h"

#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct sqlite3;

struct LoginUser {
    int id;
    std::string name;
    std::string registerNo;
    std::string passwordHash;
    std::string salt;
    std::string role;
};

struct SessionUser {
    int id;
    std::string name;
    std::string registerNo;
    std::string role;
};

struct Attempt {
    int id;
    int userId;
    long long startTime;
    long long submitTime;
    std::string status;
};

struct SavedAnswer {
    std::string chosen;
    bool marked;
};

struct ResultRow {
    int resultId;
    int attemptId;
    int userId;
    std::string name;
    std::string registerNo;
    int score;
    int total;
    double percentage;
    int correct;
    int wrong;
    int skipped;
    std::string status;
    long long startTime;
    long long submitTime;
};

enum class StoreState {
    Saved,
    AlreadyDone,
    NotFound,
    NotOwner
};

// All SQL lives in this class. The rest of the program does not write queries.
class Database {
public:
    Database(const std::string& dbPath, const std::string& schemaPath);
    ~Database();

    void createUser(const std::string& name,
                    const std::string& registerNo,
                    const std::string& passwordHash,
                    const std::string& salt,
                    const std::string& role);

    std::optional<LoginUser> findUserByRegister(const std::string& registerNo);
    void createSession(const std::string& token, int userId, long long createdAt);
    void deleteSession(const std::string& token);
    std::optional<SessionUser> findUserBySession(const std::string& token);
    void setAdminPassword(const std::string& registerNo,
                          const std::string& name,
                          const std::string& passwordHash,
                          const std::string& salt);

    std::vector<QuestionRecord> listQuestions();
    int insertQuestion(const QuestionRecord& question);
    bool updateQuestion(const QuestionRecord& question);
    bool deleteQuestion(int questionId);

    int createAttempt(int userId, long long startTime, const std::vector<int>& questionIds);
    std::optional<Attempt> getAttempt(int attemptId);
    std::optional<Attempt> getOpenAttempt(int userId);
    std::vector<QuestionRecord> getAttemptQuestions(int attemptId);
    std::map<int, SavedAnswer> getSavedAnswers(int attemptId);
    void saveAnswer(int attemptId,
                    int userId,
                    int questionId,
                    const std::string& chosen,
                    bool marked,
                    long long now);

    StoreState storeResultIfOpen(int attemptId,
                                 int userId,
                                 int score,
                                 int total,
                                 double percentage,
                                 int correct,
                                 int wrong,
                                 int skipped,
                                 const std::string& status,
                                 long long submitTime);

    std::optional<ResultRow> findResult(int attemptId);
    std::vector<ResultRow> resultsForUser(int userId);
    std::vector<ResultRow> allResults(const std::string& registerNo);
    int countStudents();
    int countResults(const std::string& status);

private:
    sqlite3* db_;
    mutable std::mutex mutex_;

    void exec(const std::string& sql);
    void rollbackQuiet();
    void seed();
    int countQuestions();
    std::optional<LoginUser> findUserByRegisterUnlocked(const std::string& registerNo);
    std::vector<ResultRow> queryResults(const char* sql, int userId, const std::string& registerNo, int mode);
};
