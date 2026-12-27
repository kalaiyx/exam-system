#include "Result.h"

// Concept: constructor. It calculates percentage and PASS or FAIL in one place.
Result::Result(int correctCount, int wrongCount, int skippedCount)
    : correct(correctCount),
      wrong(wrongCount),
      skipped(skippedCount),
      score(correctCount),
      total(correctCount + wrongCount + skippedCount),
      percentage(0.0),
      status("FAIL") {
    // One correct answer is one mark. Wrong and skipped answers give 0.
    if (total > 0) {
        percentage = (static_cast<double>(score) * 100.0) / static_cast<double>(total);
    }
    if (percentage >= PASS_PERCENTAGE) {
        status = "PASS";
    }
}

// The Result object does not own a file or a pointer.
// Database is the class whose destructor releases a real resource.
Result::~Result() {}

int Result::getCorrect() const { return correct; }
int Result::getWrong() const { return wrong; }
int Result::getSkipped() const { return skipped; }
int Result::getScore() const { return score; }
int Result::getTotal() const { return total; }
double Result::getPercentage() const { return percentage; }
std::string Result::getStatus() const { return status; }
