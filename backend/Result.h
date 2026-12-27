#pragma once

#include <string>

// Pass mark from the project rules: 33 percent or more.
const double PASS_PERCENTAGE = 33.0;

// Concept: encapsulation. Marks stay private. The page reads them through getters.
class Result {
private:
    int correct;
    int wrong;
    int skipped;
    int score;
    int total;
    double percentage;
    std::string status;

public:
    Result(int correctCount, int wrongCount, int skippedCount);
    ~Result();

    int getCorrect() const;
    int getWrong() const;
    int getSkipped() const;
    int getScore() const;
    int getTotal() const;
    double getPercentage() const;
    std::string getStatus() const;
};
