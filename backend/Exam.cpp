#include "Exam.h"

#include <algorithm>
#include <random>

Exam::Exam() {}

Exam::~Exam() {}

std::vector<QuestionRecord> Exam::pickRandom(std::vector<QuestionRecord> all, int count) const {
    if (static_cast<int>(all.size()) < count) {
        throw AppError(400, "Not enough questions. At least 10 are needed.");
    }

    // Concept: STL vector. The questions sit in a vector, then 10 of them are kept.
    std::random_device device;
    std::mt19937 generator(device());
    std::shuffle(all.begin(), all.end(), generator);
    all.resize(static_cast<std::size_t>(count));
    return all;
}

GradeCount Exam::grade(const std::vector<QuestionRecord>& questions,
                       const std::map<int, std::string>& answers) const {
    GradeCount count{0, 0, 0};

    for (const auto& question : questions) {
        // Concept: STL map. The key is the question id and the value is the chosen option.
        auto it = answers.find(question.id);
        if (it == answers.end() || it->second.empty()) {
            count.skipped++;
        } else if (it->second == question.answer) {
            count.correct++;
        } else {
            count.wrong++;
        }
    }
    return count;
}

std::vector<SubjectScore> Exam::subjectScores(const std::vector<QuestionRecord>& questions,
                                              const std::map<int, std::string>& answers) const {
    std::vector<SubjectScore> scores;

    for (const auto& question : questions) {
        std::size_t index = scores.size();
        for (std::size_t i = 0; i < scores.size(); ++i) {
            if (scores[i].subject == question.subject) {
                index = i;
                break;
            }
        }
        if (index == scores.size()) {
            scores.push_back(SubjectScore{question.subject, 0, 0});
        }

        scores[index].total += 1;
        auto it = answers.find(question.id);
        if (it != answers.end() && it->second == question.answer) {
            scores[index].correct += 1;
        }
    }
    return scores;
}
