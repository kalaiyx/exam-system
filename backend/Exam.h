#pragma once

#include "AppError.h"

#include <map>
#include <string>
#include <vector>

// One exam paper has this many questions and this many seconds.
const int EXAM_QUESTION_COUNT = 10;
const int EXAM_TIME_SECONDS = 10 * 60;

struct QuestionRecord {
    int id;
    std::string subject;
    std::string question;
    std::string optionA;
    std::string optionB;
    std::string optionC;
    std::string optionD;
    std::string answer;
};

struct GradeCount {
    int correct;
    int wrong;
    int skipped;
};

struct SubjectScore {
    std::string subject;
    int correct;
    int total;
};

// Exam logic: pick questions, check answers, and group marks by subject.
class Exam {
public:
    Exam();
    ~Exam();

    std::vector<QuestionRecord> pickRandom(std::vector<QuestionRecord> all, int count) const;

    GradeCount grade(const std::vector<QuestionRecord>& questions,
                     const std::map<int, std::string>& answers) const;

    std::vector<SubjectScore> subjectScores(const std::vector<QuestionRecord>& questions,
                                            const std::map<int, std::string>& answers) const;
};
